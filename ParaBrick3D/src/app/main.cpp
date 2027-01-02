#include "gameplay/LevelLoader.hpp"
#include "platform/Window.hpp"
#include "renderer/Renderer.hpp"

#include <SDL_events.h>

#include <chrono>
#include <cstdlib>
#include <deque>
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace {

using namespace parabrick;
using parabox::PushSolver;
using parabox::Vec;
namespace fs = std::filesystem;
constexpr std::string_view firstSolution = "DSSDSDWWWWSAWDDWDDSSASSAAASS";
constexpr std::string_view gallerySolution = "DDSDWWWWWDW";

Level readLevel(const fs::path& assets, std::size_t index) {
    return loadLevel(assets / "levels" / (std::string(levelIds.at(index)) + ".json"));
}

std::size_t levelIndex(std::string_view selector) {
    for (std::size_t i = 0; i < levelIds.size(); ++i) {
        if (selector == levelIds[i] || selector == std::to_string(i + 1)) return i;
    }
    throw std::runtime_error("unknown level: " + std::string(selector) + " (expected 1.."
                             + std::to_string(levelIds.size()) + " or level id)");
}

Vec smokeDirection(char key) {
    switch (key) {
        case 'W': return {0, -1};
        case 'S': return {0, 1};
        case 'A': return {-1, 0};
        case 'D': return {1, 0};
        default: throw std::logic_error("invalid smoke direction");
    }
}

// 经过真实的进出箱、套箱和镜像重入路径，其他关卡只渲染初始帧。
std::string_view smokePath(std::string_view id) {
    if (id == "l01-enter-two-sides") return "DDWDA";
    if (id == "l02-separate") return "DDDWWA";
    if (id == "l03-round-corners") return "AWWASS";
    if (id == "l05-enter") return "DWWWAWDDDDD";
    if (id == "l10-pack") return "DSSDSAAWWASSSSASDWDS";
    if (id == "l11-narrow-door-two-deep") return "DDWWSAASSSS";
    if (id == "l17-flip-first") return "DSSDDA";
    if (id == "l19-flip-elbows") return "ASAADSSSSAWDDD";
    if (id == "l20-flip-ref-basket") return "SSW";
    if (id == "l21-gallery") return gallerySolution;
    return {};
}

void headlessSmoke(const fs::path& assets) {
    const HudFont font(assets);
    for (std::size_t i = 0; i < levelIds.size(); ++i) {
        auto level = readLevel(assets, i);
        auto& solver = level.solver;
        if (solver.isWin()) throw std::runtime_error(level.id + " starts solved");
        if (i != 0 && level.id != "l21-gallery") continue;
        const auto solution = i == 0 ? firstSolution : gallerySolution;
        const auto initial = solver.entities();
        const int start = solver.spot(PushSolver::playerId).room;
        bool entered = false;
        for (const char key : solution) {
            if (!solver.move(PushSolver::playerId, smokeDirection(key))) throw std::runtime_error("blocked smoke move");
            entered |= solver.spot(PushSolver::playerId).room != start;
        }
        if (!entered || !solver.isWin()) throw std::runtime_error("failed to solve " + level.id);
        for (std::size_t step = solution.size(); step > 0; --step) {
            if (!solver.undo() || solver.stepCount() != step - 1 || solver.isWin()) {
                throw std::runtime_error("failed to undo " + level.id);
            }
        }
        for (std::size_t entity = 0; entity < initial.size(); ++entity) {
            if (!(solver.spot(entity) == initial[entity].spot)) {
                throw std::runtime_error("failed to restore " + level.id);
            }
        }
    }
    std::cout << "Headless smoke passed: loaded " << levelIds.size() << " levels and "
              << font.width << "x" << font.height << " font, solved and undid first level and gallery\n";
}

class Simulator {
public:
    Simulator(const fs::path& assets, std::size_t index)
        : assets_(assets), index_(index), level_(readLevel(assets, index)) {
        workshop_.enterRoom(level_);
        updateHud();
        fitCamera();
    }

    void run(bool smoke) {
        Renderer renderer(assets_);
        if (smoke) {
            const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
            exports_ = fs::temp_directory_path() / ("parabrick-render-" + std::to_string(stamp));
            if (!fs::create_directory(exports_)) throw std::runtime_error("cannot create smoke directory");
            try {
                smokeRender(renderer);
            } catch (...) {
                fs::remove_all(exports_);
                throw;
            }
            fs::remove_all(exports_);
            return;
        }
        using Clock = std::chrono::steady_clock;
        constexpr auto frameInterval = std::chrono::nanoseconds(1'000'000'000 / 60);
        auto previous = Clock::now();
        while (true) {
            const auto frameStart = Clock::now();
            advance(std::chrono::duration<float>(frameStart - previous).count());
            previous = frameStart;
            const bool wasGamepad = window_.usingGamepad();
            const Input input = window_.pollInput();
            if (input.quit) return;
            if (wasGamepad != window_.usingGamepad()) updateHud();
            for (const auto event : input.actions) handle(event.action, event.repeat);
            if (!animation_.passage) {
                camera_.orbit(-input.orbitX * 0.008F, input.orbitY * 0.008F);
                camera_.pan(input.panX, input.panY, Window::height);
                camera_.zoom(input.zoom);
            }

            int width = 0;
            int height = 0;
            window_.drawableSize(width, height);
            if (width > 0 && height > 0) {
                renderFrame(renderer, width, height);
                window_.present();
            }
            std::this_thread::sleep_until(frameStart + frameInterval);
        }
    }

private:
    fs::path assets_;
    std::size_t index_;
    Level level_;
    Window window_;
    HudText hud_;
    OrbitCamera camera_;
    Animation animation_;
    Particles particles_;
    Workshop workshop_;
    std::array<std::vector<Room>, levelIds.size()> editedRooms_;
    static constexpr std::size_t customIndex = levelIds.size();
    std::optional<Level> custom_;

    fs::path exports_ = assets_.parent_path() / "exports";
    std::size_t nextModel_{};
    bool screenshot_{};
    std::string toast_;
    float toastTime_{};
    std::vector<Vec> replay_;
    std::deque<Action> pendingMoves_;
    float replayDelay_{};

    void notify(std::string message) {
        toast_ = std::move(message);
        toastTime_ = 2.5F;
    }

    fs::path nextOutput(const std::string& prefix, const char* extension) const {
        for (unsigned i = 1; ; ++i) {
            std::ostringstream stem;
            stem << prefix << std::setfill('0') << std::setw(3) << i;
            const auto file = exports_ / (stem.str() + extension);
            if (fs::exists(file)) continue;
            if (file.extension() == ".obj" && fs::exists(exports_ / (stem.str() + ".mtl"))) continue;
            return file;
        }
    }

    void importModel() {
        std::vector<fs::path> paths;
        for (const auto& directory : {assets_ / "models", exports_}) {
            if (!fs::exists(directory)) continue;
            const auto first = paths.size();
            for (const auto& entry : fs::directory_iterator(directory)) {
                if (entry.is_regular_file() && entry.path().extension() == ".obj") paths.push_back(entry.path());
            }
            std::sort(paths.begin() + first, paths.end());
        }
        if (paths.empty()) return notify("未找到 OBJ 模型");
        const auto& file = paths[nextModel_++ % paths.size()];
        auto& objects = level_.rooms.at(currentRoom()).decorations;
        Entity object;
        object.mesh = MeshKind::CustomObj;
        const fs::path directory = file.parent_path() == exports_ ? "exports" : "assets/models";
        object.customMesh = (directory / file.filename()).generic_string();
        const auto loaded = std::find_if(objects.begin(), objects.end(), [&](const Entity& e) {
            return e.customMesh == object.customMesh;
        });
        object.geometry = loaded == objects.end() ? std::make_shared<ObjMesh>(ObjIO::loadObj(file)) : loaded->geometry;
        object.material = object.geometry->parts.front().material;
        float halfHeight = 0;
        for (const auto& vertex : object.geometry->vertices) halfHeight = std::max(halfHeight, vertex.position.y);
        object.transform.position = workshop_.cursorPosition(level_) + Vec3{0, halfHeight, 0};
        objects.push_back(std::move(object));
        workshop_.select(level_.rooms.at(currentRoom()), objects.size() - 1);
        fitCamera();
        notify("已导入：" + file.filename().string());
    }

    void startReplay() {
        if (!level_.solver.stepCount()) return notify("暂无步数可回放");
        replay_ = level_.solver.moveDirs();
        replayDelay_ = 0.20F;
        toast_.clear();
        workshop_.active = false;
        level_.solver.reset();
        clearMotion();
        workshop_.enterRoom(level_);
        fitCamera();
    }

    void executeFile(FileAction action) {
        const auto file = exports_ / "custom_level.json";
        try {
            switch (action) {
                case FileAction::SaveLevel:
                    saveLevelJson(level_, file);
                    return notify("已保存：exports/custom_level.json");
                case FileAction::LoadLevel:
                    if (!fs::exists(file)) return notify("尚无已保存关卡");
                    custom_ = loadSavedLevel(file);
                    changeLevel(customIndex);
                    return notify("已读取：exports/custom_level.json");
                case FileAction::ExportObj: {
                    const auto id = level_.id.substr(0, level_.id.find('-'));
                    const auto path = nextOutput("room_" + id + "_", ".obj");
                    ObjIO::exportRoomObj(level_, currentRoom(), path);
                    return notify("已导出：exports/" + path.filename().string());
                }
                case FileAction::ImportObj: return importModel();
                case FileAction::Screenshot: screenshot_ = true; return;
                case FileAction::Replay: return startReplay();
            }
        } catch (const std::exception& error) {
            std::cerr << fileActions.at(static_cast<std::size_t>(action)) << ": " << error.what() << '\n';
            if (action == FileAction::LoadLevel) return notify("读取失败，请检查关卡和模型文件");
            if (action == FileAction::ImportObj) return notify("导入失败，请检查 OBJ 和 MTL 文件");
            notify("写入失败，请检查目录权限和存储空间");
        }
    }

    void renderFrame(Renderer& renderer, int width, int height) {
        const auto player = level_.solver.spot(PushSolver::playerId);
        camera_.constrain(level_.rooms.at(player.room), level_.solver.room(player.room), player.flip);
        renderer.render(level_, animation_, particles_, camera_, hud_, workshop_, width, height);
        if (!screenshot_) return;
        screenshot_ = false;
        try {
            const auto file = nextOutput("shot_", ".png");
            renderer.captureScreenshot(file, width, height);
            notify("已截屏：exports/" + file.filename().string());
        } catch (const std::exception& error) {
            std::cerr << "PNG: " << error.what() << '\n';
            notify("截屏失败，请检查目录权限和存储空间");
        }
        updateHud();
    }

    void advance(float seconds) {
        animation_.advance(seconds);
        particles_.advance(seconds);
        if (!workshop_.active) particles_.emitIdle(level_, animation_);
        if (!toast_.empty() && (toastTime_ -= seconds) <= 0) {
            toast_.clear();
            hud_.toast.clear();
        }
        if (!pendingMoves_.empty() && !animation_.moving()) {
            const auto action = pendingMoves_.front();
            pendingMoves_.pop_front();
            handle(action);
        }
        if (replay_.empty() || (replayDelay_ -= seconds) > 0) return;
        const auto step = level_.solver.stepCount();
        if (step == replay_.size()) {
            replay_.clear();
            notify("回放完成");
        } else {
            const int previous = currentRoom();
            moveInRoom(replay_[step]);
            if (level_.solver.stepCount() != step + 1) throw std::logic_error("replay move failed");
            if (currentRoom() != previous) workshop_.enterRoom(level_);
            replayDelay_ = animation_.passage ? 0.32F : 0.20F;
        }
        updateHud();
    }

    void smokeRender(Renderer& renderer) {
        int width, height;
        window_.drawableSize(width, height);
        if (width <= 0 || height <= 0) throw std::runtime_error("empty drawable");
        const auto press = [&](SDL_Keycode key, bool repeat = false) {
            SDL_Event event{};
            event.type = SDL_KEYDOWN;
            event.key.keysym.sym = key;
            event.key.repeat = repeat;
            if (SDL_PushEvent(&event) != 1) throw std::runtime_error("cannot enqueue SDL key");
            const auto input = window_.pollInput();
            if (input.actions.size() != 1) throw std::runtime_error("expected one keyboard action");
            handle(input.actions.front().action, input.actions.front().repeat);
        };
        const auto state = [](GLenum name) {
            GLint value;
            glGetIntegerv(name, &value);
            return value;
        };
        const auto drawFrame = [&] {
            renderFrame(renderer, width, height);
            window_.present();
            GLint viewport[4]{};
            glGetIntegerv(GL_VIEWPORT, viewport);
            if (state(GL_DRAW_FRAMEBUFFER_BINDING) || state(GL_READ_FRAMEBUFFER_BINDING)
                || state(GL_FRONT_FACE) != GL_CCW || viewport[0] || viewport[1]
                || viewport[2] != width || viewport[3] != height
                || state(GL_CURRENT_PROGRAM) || state(GL_VERTEX_ARRAY_BINDING)
                || state(GL_ARRAY_BUFFER_BINDING) || state(GL_TEXTURE_BINDING_2D)
                || state(GL_ACTIVE_TEXTURE) != GL_TEXTURE0 || state(GL_UNPACK_ALIGNMENT) != 4
                || state(GL_PACK_ALIGNMENT) != 4
                || state(GL_BLEND_SRC_RGB) != GL_ONE || state(GL_BLEND_DST_RGB) != GL_ZERO
                || state(GL_BLEND_SRC_ALPHA) != GL_ONE || state(GL_BLEND_DST_ALPHA) != GL_ZERO
                || state(GL_DEPTH_WRITEMASK) != GL_TRUE || glIsEnabled(GL_SCISSOR_TEST) != GL_FALSE
                || !glIsEnabled(GL_DEPTH_TEST) || !glIsEnabled(GL_CULL_FACE) || glIsEnabled(GL_BLEND)
                || glIsEnabled(GL_POLYGON_OFFSET_FILL)) {
                throw std::runtime_error("GLES state not restored after " + level_.id);
            }
            const GLenum error = glGetError();
            if (error != GL_NO_ERROR) {
                throw std::runtime_error(level_.id + ": GLES error " + std::to_string(error));
            }
        };
        const auto pixels = [&] {
            renderFrame(renderer, width, height);
            std::vector<GLubyte> image(width * height * 4);
            glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, image.data());
            if (glGetError() != GL_NO_ERROR) throw std::runtime_error("GLES readback failed at " + hud_.mode);
            return image;
        };
        const auto changedPixels = [&](const auto& a, const auto& b) {
            int changed = 0;
            for (int y = height / 4; y < 3 * height / 4; ++y) {
                for (int x = width / 4; x < 3 * width / 4; ++x) {
                    const auto i = (y * width + x) * 4;
                    if (std::abs(a[i + 1] - b[i + 1]) > 5) ++changed;
                }
            }
            return changed;
        };
        const auto start = index_;
        for (std::size_t i = 0; i < levelIds.size(); ++i) {
            if (level_.id != levelIds[(start + i) % levelIds.size()] || level_.solver.stepCount() != 0) {
                throw std::runtime_error("unexpected initial level state: " + level_.id);
            }
            if (particles_.size()) throw std::runtime_error("particles survived level change");
            advance(0.1F);
            drawFrame();
            if (index_ == 0) {
                constexpr float quarter = 1.570796327F;
                const auto checkMove = [&](float yaw, Action action, Vec expected) {
                    camera_.orbit(yaw - camera_.yaw(), 0);
                    const auto from = level_.solver.spot(PushSolver::playerId);
                    handle(action);
                    if (!(level_.solver.spot(PushSolver::playerId).cell == from.cell + expected)) {
                        throw std::runtime_error("move did not follow camera");
                    }
                    advance(Animation::rollDuration);
                    drawFrame();
                    handle(Action::Undo);
                };
                checkMove(quarter, Action::Up, {-1, 0});
                checkMove(quarter, Action::Right, {0, -1});
                checkMove(2 * quarter, Action::Up, {0, 1});
                checkMove(2 * quarter, Action::Right, {-1, 0});
                checkMove(-quarter, Action::Up, {1, 0});
                checkMove(-quarter, Action::Right, {0, 1});
                handle(Action::ResetCamera);
                for (int step = 1; step <= 37; ++step) {
                    handle(Action::OrbitRight);
                    if (step % 4 == 0) drawFrame();
                }
                handle(Action::ResetCamera);
                std::cout << "Verified moves at +90, 180 and -90 degrees, full orbit and reset\n";
            }
            const auto path = smokePath(level_.id);
            for (char key : path) {
                const auto steps = level_.solver.stepCount();
                move(smokeDirection(key));
                if (steps == level_.solver.stepCount()) {
                    throw std::runtime_error(level_.id + ": blocked render smoke move " + std::to_string(steps + 1));
                }
                updateHud();
                const float half = (animation_.passage ? Passage::duration : Animation::rollDuration) * 0.5F;
                advance(half);
                drawFrame();
                advance(half);
                drawFrame();
            }
            if (level_.id == "l21-gallery") {
                if (level_.rooms.at(currentRoom()).name != "sanctum" || !hud_.solved
                    || particles_.victory() <= 0 || particles_.size() < 20) {
                    throw std::runtime_error("missing gallery passage or victory effect");
                }
                // 秘境里没有嵌套箱。固定粒子和玩家，只推进出口幕布的波动相位。
                const auto beforeWave = pixels();
                animation_.advance(0.55F);
                const int ripples = changedPixels(beforeWave, pixels());
                if (ripples < 400) throw std::runtime_error("sanctum exit curtain missing");
                std::cout << "Verified gallery, sanctum and victory particles, exit ripples changed "
                          << ripples << " pixels\n";
            }
            std::cout << "Rendered " << level_.id << " at " << width << "x" << height
                      << " (" << path.size() << " moves)\n";
            if (i + 1 < levelIds.size()) handle(Action::NextLevel);
        }

        changeLevel(0);
        press(SDLK_d);
        advance(0.04F);
        const auto rolling = pixels();
        press(SDLK_d, true);
        press(SDLK_d);
        press(SDLK_w);
        if (level_.solver.stepCount() != 1 || changedPixels(rolling, pixels()) != 0) {
            throw std::runtime_error("rapid input interrupted a roll");
        }
        advance(0.09F);
        advance(Animation::rollDuration);
        advance(Animation::rollDuration);
        press(SDLK_d);
        advance(0.05F);
        press(SDLK_a);
        if (!animation_.passage || !animation_.passage->entering || level_.solver.stepCount() != 4) {
            throw std::runtime_error("rapid input interrupted room entry");
        }
        advance(0.16F);
        if (!animation_.passage || animation_.passage->entering || level_.solver.stepCount() != 5) {
            throw std::runtime_error("buffered exit did not follow entry");
        }
        press(SDLK_d);
        press(SDLK_z);
        advance(Passage::duration);
        if (level_.solver.stepCount() != 4 || animation_.moving()) {
            throw std::runtime_error("buffered movement survived undo");
        }
        std::cout << "Verified rapid movement, key repeat, queued room exit and undo\n";

        changeLevel(0);
        updateHud();
        const auto checkPreviews = [&](int count) {
            if (static_cast<int>(workshop_.previewCount()) != count) throw std::runtime_error("wrong palette size");
            const auto image = pixels();
            using Layout = PreviewLayout;
            if (Layout::bottom(count) > 665) throw std::runtime_error("palette overlaps HUD");
            const int size = Layout::iconSize(count);
            for (int i = 0; i < count; ++i) {
                int lit = 0;
                const int center = Layout::centerY(i, count);
                for (int y = center - size / 2 + 3; y < center + size / 2 - 3; ++y) {
                    for (int x = Layout::iconX + 3; x < Layout::iconX + size - 3; ++x) {
                        const int offset = ((height - 1 - y * height / 768) * width + x * width / 1024) * 4;
                        if (std::max({image[offset], image[offset + 1], image[offset + 2]}) > 110) ++lit;
                    }
                }
                if (lit < 40) throw std::runtime_error("empty preview: " + Layout::label(workshop_.tool, i));
            }
        };

        // 正对第一关南墙，在投影后的两道层缝及其两侧读取实际颜色。
        camera_ = OrbitCamera{0, 0.70F};
        fitCamera();
        const auto wall = pixels();
        const auto clip = camera_.projection(static_cast<float>(width) / height) * camera_.view();
        for (const float y : {1.0F, 2.0F}) {
            const auto coordinate = [&](int row) {
                return clip(row, 0) * 3 + clip(row, 1) * y + clip(row, 2) * 6.5F + clip(row, 3);
            };
            const int row = static_cast<int>((coordinate(1) / coordinate(3) + 1) * height * 0.5F);
            const auto red = [&](int dy) { return wall.at(((row + dy) * width + width / 2) * 4); };
            const int seam = std::max({red(-1), red(0), red(1)});
            if (seam < std::max(red(-4), red(4)) + 12 || red(4) < 70 || red(4) > 200) {
                throw std::runtime_error("ghost wall seam or translucent face missing at " + std::to_string(y));
            }
        }
        handle(Action::ResetCamera);

        // 以始终受光的中间地砖作参照，比较左右对称的两束斜光。
        const auto sample = [&](const std::vector<GLubyte>& image, Vec3 point) {
            const auto matrix = camera_.projection(float(width) / height) * camera_.view();
            const auto p = matrix.transformPoint(point);
            const float w = matrix(3, 0) * point.x + matrix(3, 1) * point.y + matrix(3, 2) * point.z + matrix(3, 3);
            const int x = int((p.x / w + 1) * width * 0.5F);
            const int y = int((p.y / w + 1) * height * 0.5F);
            Vec3 sum{};
            for (int dy = -2; dy <= 2; ++dy) {
                for (int dx = -2; dx <= 2; ++dx) {
                    const auto i = ((y + dy) * width + x + dx) * 4;
                    sum = sum + Vec3{float(image.at(i)), float(image.at(i + 1)), float(image.at(i + 2))};
                }
            }
            return sum * 0.04F;
        };
        const Vec3 east{4.72F, 0, 3.8F}, west{3.28F, 0, 3.8F}, lit{3, 0, 3.8F}, entrance{5, 0.55F, 1.65F};
        const auto initial = pixels();
        const auto glow = sample(initial, entrance);
        animation_.advance(0.55F);
        const auto ripple = sample(pixels(), entrance);
        press(SDLK_TAB);
        press(SDLK_5);
        const auto recess = sample(pixels(), entrance);
        const auto originalSun = level_.rooms[0].directional.vector;
        press(SDLK_t);
        press(SDLK_t);
        for (int i = 0; i < 8; ++i) press(SDLK_d);
        press(SDLK_TAB);
        const auto rotated = pixels();
        const float leftContrast = sample(initial, lit).x - sample(initial, east).x;
        const float rightContrast = sample(rotated, lit).x - sample(rotated, west).x;
        const float darkening = sample(initial, west).x - sample(rotated, west).x;
        std::cout << "Crate shadow contrast before/after rotating sun: " << leftContrast << " / " << rightContrast
                  << "; west side darkening: " << darkening
                  << "; portal green before/ripple/recess: " << glow.y << " / " << ripple.y << " / " << recess.y << '\n';
        if (leftContrast < 32 || rightContrast < 32 || darkening < 32
            || std::abs(sample(initial, lit).x - sample(rotated, lit).x) > 8) {
            throw std::runtime_error("directional shadow failed to move");
        }
        if (glow.y < recess.y + 60 || glow.y >= 240 || std::abs(ripple.y - glow.y) < 8) {
            throw std::runtime_error("translucent portal ripple missing");
        }
        level_.rooms[0].directional.vector = originalSun;
        workshop_ = {};
        workshop_.enterRoom(level_);
        updateHud();

        GLuint bindings[4], samplers[4];
        glGenTextures(4, bindings);
        glGenSamplers(4, samplers);
        for (int i = 0; i < 4; ++i) {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, bindings[i]);
            glBindSampler(i, samplers[i]);
        }
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(2.75F, -3.25F);
        glDepthFunc(GL_GEQUAL);
        glClearDepthf(0.25F);
        glCullFace(GL_FRONT);
        glBlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_SUBTRACT);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        const auto before = pixels();
        const auto phase = animation_.membranePhase;
        advance(0.31F);
        advance(0.32F);
        animation_.membranePhase = phase;
        const auto after = pixels();
        GLboolean depthWrite;
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
        if (!particles_.size() || before == after || depthWrite || !glIsEnabled(GL_BLEND)) {
            throw std::runtime_error("particle pixels or caller state missing");
        }
        handle(Action::ToggleMode);
        handle(Action::RightShoulder);
        glEnable(GL_SCISSOR_TEST);
        glScissor(7, 9, 23, 31);
        checkPreviews(10);
        GLint box[4]{};
        glGetIntegerv(GL_SCISSOR_BOX, box);
        if (!glIsEnabled(GL_SCISSOR_TEST) || box[0] != 7 || box[1] != 9 || box[2] != 23 || box[3] != 31) {
            throw std::runtime_error("caller scissor state lost");
        }
        glDisable(GL_SCISSOR_TEST);
        handle(Action::ToggleMode);
        if (state(GL_ACTIVE_TEXTURE) != GL_TEXTURE3 || state(GL_CULL_FACE_MODE) != GL_FRONT
            || state(GL_BLEND_EQUATION_RGB) != GL_FUNC_REVERSE_SUBTRACT
            || state(GL_BLEND_EQUATION_ALPHA) != GL_FUNC_SUBTRACT) {
            throw std::runtime_error("caller texture unit, culling or blend equations lost");
        }
        GLfloat factor{}, units{}, clearDepth{};
        glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &factor);
        glGetFloatv(GL_POLYGON_OFFSET_UNITS, &units);
        glGetFloatv(GL_DEPTH_CLEAR_VALUE, &clearDepth);
        if (!glIsEnabled(GL_POLYGON_OFFSET_FILL) || factor != 2.75F || units != -3.25F
            || state(GL_DEPTH_FUNC) != GL_GEQUAL || clearDepth != 0.25F) {
            throw std::runtime_error("caller polygon offset or depth state lost");
        }
        for (int i = 0; i < 4; ++i) {
            glActiveTexture(GL_TEXTURE0 + i);
            if (static_cast<GLuint>(state(GL_TEXTURE_BINDING_2D)) != bindings[i]
                || static_cast<GLuint>(state(GL_SAMPLER_BINDING)) != samplers[i]) {
                throw std::runtime_error("caller texture binding lost on unit " + std::to_string(i));
            }
        }
        glDeleteSamplers(4, samplers);
        glDeleteTextures(4, bindings);
        glDisable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(0, 0);
        glDepthFunc(GL_LESS);
        glClearDepthf(1);
        glActiveTexture(GL_TEXTURE0);
        glCullFace(GL_BACK);
        glBlendEquation(GL_FUNC_ADD);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        std::cout << "Verified ghost wall seams, translucent faces, texture units 0/1/2/3, samplers and polygon offset\n";
        drawFrame();
        handle(Action::Right);
        handle(Action::Undo);
        if (particles_.size()) throw std::runtime_error("particles survived undo");
        for (const char key : firstSolution) {
            move(smokeDirection(key));
            advance(Passage::duration);
        }
        updateHud();
        if (!hud_.solved || particles_.victory() <= 0 || particles_.size() < 16) {
            throw std::runtime_error("missing victory effect");
        }
        drawFrame();
        advance(0.2F);
        drawFrame();
        handle(Action::Left);
        if (index_ != 0 || hud_.solved) throw std::runtime_error("left did not move after victory");
        handle(Action::Undo);
        if (!hud_.solved || particles_.victory() != 1 || particles_.size()) {
            throw std::runtime_error("undo to victory did not restore the board");
        }
        const auto solution = level_.solver.moveDirs();
        for (int i = 0; i < 8; ++i) handle(Action::OrbitRight);
        press(SDLK_h);
        advance(0.21F);
        if (level_.solver.moveDirs() != std::vector<Vec>{solution.front()}) {
            throw std::runtime_error("replay direction changed with camera");
        }
        drawFrame();
        handle(Action::Undo);
        if (!replay_.empty() || level_.solver.stepCount() != 1) throw std::runtime_error("replay stop failed");
        handle(Action::Undo);
        if (level_.solver.stepCount()) throw std::runtime_error("undo after replay failed");
        for (auto dir : solution) moveInRoom(dir);
        handle(Action::ResetCamera);
        handle(Action::ToggleMode);
        press(SDLK_6);
        handle(Action::Up);
        handle(Action::ButtonA);
        if (replay_ != solution || workshop_.active || level_.solver.stepCount()) {
            throw std::runtime_error("workshop replay failed");
        }
        bool passage = false;
        for (int frame = 0; frame < 240 && !replay_.empty(); ++frame) {
            advance(0.05F);
            if (!replay_.empty() && !hud_.banner.empty()) throw std::runtime_error("replay banner");
            if (animation_.passage && !passage) {
                passage = true;
                drawFrame();
            }
            if (frame % 20 == 0) drawFrame();
        }
        if (!passage || !replay_.empty() || !hud_.solved || level_.solver.moveDirs() != solution
            || hud_.toast != "回放完成" || !particles_.size()) throw std::runtime_error("replay finish failed");
        drawFrame();
        std::cout << "Verified replay, interruption, undo, room passages and victory in " << solution.size() << " moves\n";
        advance(0.1F);
        handle(Action::Reset);
        if (particles_.size()) throw std::runtime_error("particles survived reset");
        std::cout << "Rendered particles, verified pixels, depth writes, blending, undo, victory and reset\n";

        // 在外廊空地摆放三个构件，保留一步可撤销记录检查模式隔离。
        handle(Action::Right);
        advance(Animation::rollDuration);
        const auto steps = level_.solver.stepCount();
        const auto& room = level_.rooms.at(currentRoom());
        const auto count = room.decorations.size();
        handle(Action::ToggleMode);
        handle(Action::ModelTool);
        handle(Action::Confirm);
        handle(Action::Undo);
        handle(Action::Reset);
        if (room.decorations.size() != count || level_.solver.stepCount() != steps) {
            throw std::runtime_error("workshop delete changed play history or left the object");
        }
        handle(Action::Showcase);
        drawFrame();
        for (int i = 0; i < 2; ++i) {
            handle(Action::Left);
            handle(Action::Down);
        }
        for (const auto kind : objectKinds) {
            if (kind == MeshKind::Door) break;
            handle(Action::NextItem);
        }
        for (int i = 0; i < 3; ++i) {
            handle(Action::Confirm);
            handle(Action::NextItem);
            handle(Action::Right);
            handle(Action::Right);
        }
        handle(Action::Fit);
        drawFrame();
        handle(Action::TransformTool);
        handle(Action::Raise);
        handle(Action::ButtonX);
        handle(Action::Right);
        drawFrame();
        handle(Action::MaterialTool);
        handle(Action::Right);
        handle(Action::ButtonB);
        handle(Action::Up);
        handle(Action::Raise);
        const auto plain = pixels();
        handle(Action::NextItem);
        const auto stone = pixels();
        const auto margin = width * 4 * (height / 5);
        if (std::equal(plain.begin() + margin, plain.end() - margin, stone.begin() + margin)) {
            throw std::runtime_error("workshop texture did not change scene pixels");
        }
        drawFrame();
        handle(Action::ButtonX);
        handle(Action::NextItem);
        handle(Action::ButtonX);
        drawFrame();
        handle(Action::LightTool);
        handle(Action::Left);
        drawFrame();
        handle(Action::NextItem);
        handle(Action::Up);
        handle(Action::NextItem);
        handle(Action::Right);
        drawFrame();
        handle(Action::ToggleMode);
        drawFrame();
        if (workshop_.active || room.decorations.size() != count + 9 || steps != 1
            || level_.solver.stepCount() != steps || !level_.solver.undo()) {
            throw std::runtime_error("workshop scene or play history lost");
        }
        std::cout << "Rendered workshop: six primitives, door, window, wall, axes, materials and both lights\n";

        handle(Action::LeftShoulder);
        if (level_.id != "l21-gallery") throw std::runtime_error("L1 did not wrap to the gallery");
        press(SDLK_TAB);
        press(SDLK_3);
        for (int i = 0; i < 3; ++i) press(SDLK_t);
        if (!workshop_.editingSurface()) throw std::runtime_error("gallery control net missing");
        drawFrame();
        press(SDLK_TAB);
        handle(Action::RightShoulder);
        if (index_ != 0) throw std::runtime_error("R1 did not wrap to the first level");
        press(SDLK_LEFTBRACKET);
        if (level_.id != "l21-gallery") throw std::runtime_error("[ did not wrap to the gallery");
        press(SDLK_RIGHTBRACKET);
        handle(Action::ToggleMode);
        handle(Action::LevelTool);
        handle(Action::ButtonA);
        if (!level_.solver.room(0).walls.count({3, 3})) throw std::runtime_error("built-in edit failed");
        const auto selectBrush = [&](Brush brush, Action next) {
            for (std::size_t i = 0; i < brushNames.size() && workshop_.brush != brush; ++i) handle(next);
            if (workshop_.brush != brush) throw std::runtime_error("failed to select brush");
        };
        const auto resize = [&](Action action, int expectedWidth, int expectedHeight) {
            const auto view = camera_.view();
            handle(action);
            const auto& grid = level_.solver.room(currentRoom());
            const auto& scene = level_.rooms.at(currentRoom());
            if (grid.width != expectedWidth || grid.height != expectedHeight
                || scene.width != grid.width || scene.height != grid.height
                || view.values == camera_.view().values) {
                throw std::runtime_error("room resize or camera fit failed");
            }
            drawFrame();
        };
        selectBrush(Brush::Size, Action::NextItem);
        resize(Action::Right, 8, 7);
        handle(Action::Start);
        if (level_.id != "custom" || hud_.solved || !(workshop_.cursor == Vec{4, 3})) {
            throw std::runtime_error("blank map was not initialized");
        }
        resize(Action::Down, 9, 8);
        for (const bool gamepad : {false, true}) {
            hud_ = hudText(level_, index_, levelIds.size(), workshop_, gamepad);
            checkPreviews(8);
        }
        resize(Action::Up, 9, 7);
        selectBrush(Brush::Portal, Action::ButtonX);
        for (int i = 0; i < 3; ++i) handle(Action::Right);
        handle(Action::ButtonA);
        drawFrame();
        handle(Action::ToggleMode);
        for (int i = 0; i < 3; ++i) {
            handle(Action::Right);
            advance(Passage::duration);
        }
        if (currentRoom() != 1) throw std::runtime_error("custom room entry failed");
        handle(Action::ToggleMode);
        selectBrush(Brush::Size, Action::ButtonX);
        resize(Action::Right, 6, 5);
        selectBrush(Brush::PlayerGoal, Action::ButtonX);
        handle(Action::ButtonA);
        drawFrame();
        handle(Action::ToggleMode);
        handle(Action::ButtonB);
        if (level_.solver.stepCount() || currentRoom() != 1) throw std::runtime_error("old history survived edit");
        handle(Action::Right);
        handle(Action::Right);
        advance(Animation::rollDuration);
        if (!hud_.solved || level_.solver.stepCount() != 2) throw std::runtime_error("custom win failed");
        handle(Action::ButtonB);
        if (hud_.solved || level_.solver.stepCount() != 1) throw std::runtime_error("custom undo failed");
        handle(Action::ButtonX);
        if (level_.solver.stepCount() || currentRoom() != 1) throw std::runtime_error("custom reset failed");
        handle(Action::RightShoulder);
        if (index_ != 0 || level_.solver.room(0).walls.count({3, 3}) || level_.rooms[0].width != 7
            || level_.rooms[0].decorations.size() != count + 9) {
            throw std::runtime_error("built-in grid or workshop decorations lost");
        }
        handle(Action::PreviousLevel);
        if (index_ != customIndex || currentRoom() != 1 || level_.rooms[1].width != 6
            || level_.solver.room(1).width != 6 || !level_.solver.room(1).playerGoals.count({2, 2})) {
            throw std::runtime_error("custom map lost after switching");
        }
        handle(Action::ToggleMode);
        handle(Action::LevelTool);
        selectBrush(Brush::Size, Action::NextItem);
        handle(Action::Showcase);
        if (currentRoom() || level_.solver.entities().size() != 1 || !level_.solver.room(1).playerGoals.empty()) {
            throw std::runtime_error("V did not replace the custom map");
        }
        drawFrame();
        std::cout << "Verified all 18 workshop previews, room resizing, camera fit, scissor restoration, "
                     "keyboard and gamepad HUDs, gamepad switching and custom playtest\n";

        handle(Action::LeftShoulder);
        if (workshop_.tool != Tool::File) throw std::runtime_error("tool wrap failed");
        const auto selectFile = [&](FileAction choice) {
            for (std::size_t n = 0; n < fileActions.size() && workshop_.fileAction != choice; ++n) {
                handle(Action::ButtonX);
            }
            if (workshop_.fileAction != choice) throw std::runtime_error("file action selection failed");
        };
        selectFile(FileAction::LoadLevel);
        handle(Action::Confirm);
        if (hud_.toast != "尚无已保存关卡") throw std::runtime_error("missing level feedback failed");
        selectFile(FileAction::Replay);
        handle(Action::ButtonA);
        if (hud_.toast != "暂无步数可回放" || !workshop_.active) throw std::runtime_error("empty replay failed");
        selectFile(FileAction::ImportObj);
        // 仅使用随程序提供的两个模型，使额外放入的用户文件不影响循环顺序。
        const auto samples = exports_ / "assets/models";
        fs::create_directories(samples);
        for (const auto* name : {"crystal.obj", "crystal.mtl", "pillar.obj", "pillar.mtl"}) {
            fs::copy_file(assets_ / "models" / name, samples / name);
        }
        assets_ = samples.parent_path();
        advance(2.6F);
        const auto empty = pixels();
        handle(Action::ButtonA);
        const auto* object = workshop_.selected(level_.rooms.at(currentRoom()));
        if (!object || object->mesh != MeshKind::CustomObj || !object->geometry || hud_.toast.empty()) {
            throw std::runtime_error("model import failed");
        }
        const auto imported = pixels();
        if (std::equal(empty.begin() + margin, empty.end() - margin, imported.begin() + margin)) {
            throw std::runtime_error("imported model invisible");
        }
        handle(Action::MaterialTool);
        handle(Action::NextItem);
        handle(Action::TransformTool);
        handle(Action::Raise);
        drawFrame();
        handle(Action::FileTool);
        selectFile(FileAction::SaveLevel);
        handle(Action::Confirm);
        selectFile(FileAction::ExportObj);
        handle(Action::ButtonA);
        if (!fs::file_size(exports_ / "room_custom_001.obj") || !fs::file_size(exports_ / "room_custom_001.mtl")) {
            throw std::runtime_error("room export failed");
        }
        selectFile(FileAction::ImportObj);
        handle(Action::ButtonA);
        handle(Action::ButtonA);
        if (level_.rooms.at(currentRoom()).decorations.size() != 3
            || level_.rooms.at(currentRoom()).decorations.back().customMesh != "exports/room_custom_001.obj") {
            throw std::runtime_error("model cycle failed");
        }
        drawFrame();
        selectFile(FileAction::LoadLevel);
        handle(Action::ButtonA);
        if (level_.rooms.at(currentRoom()).decorations.size() != 1
            || level_.rooms.at(currentRoom()).decorations.front().material.texture != TextureKind::Stone) {
            throw std::runtime_error("saved model not restored");
        }
        selectFile(FileAction::Screenshot);
        handle(Action::Confirm);
        drawFrame();
        press(SDLK_p);
        drawFrame();
        if (!fs::file_size(exports_ / "shot_001.png") || !fs::file_size(exports_ / "shot_002.png")) {
            throw std::runtime_error("screenshot failed");
        }
        for (const bool gamepad : {false, true}) {
            hud_ = hudText(level_, index_, levelIds.size(), workshop_, gamepad, 0, toast_);
            drawFrame();
        }
        glPixelStorei(GL_PACK_ALIGNMENT, 8);
        glPixelStorei(GL_PACK_SKIP_ROWS, 1);
        renderer.render(level_, animation_, particles_, camera_, hud_, workshop_, width, height);
        renderer.captureScreenshot(exports_ / "gamepad.png", width, height);
        if (state(GL_PACK_ALIGNMENT) != 8 || state(GL_PACK_SKIP_ROWS) != 1) {
            throw std::runtime_error("screenshot lost caller pack state");
        }
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glPixelStorei(GL_PACK_SKIP_ROWS, 0);
        std::cout << "Verified SDL keys 6/P/H, gamepad HUD and custom pack state\n"
                  << "Verified OBJ import/export, JSON round-trip and PNG screenshots at " << exports_ << std::endl;
        advance(2.6F);
        if (!hud_.toast.empty()) throw std::runtime_error("toast did not expire");
        drawFrame();

        press(SDLK_2);
        for (std::size_t n = 0; n < objectKinds.size() && workshop_.item != 9; ++n) press(SDLK_t);
        press(SDLK_a);
        press(SDLK_a);
        press(SDLK_SPACE);
        const auto& patch = level_.rooms.at(currentRoom()).decorations.back();
        if (!patch.nurbs || patch.mesh != MeshKind::Nurbs) throw std::runtime_error("NURBS placement failed");
        const auto center = patch.transform.position;
        camera_ = OrbitCamera{0.35F, 0.76F};
        camera_.fit(center - Vec3{1.7F, 1, 1.7F}, center + Vec3{1.7F, 1, 1.7F}, float(width) / height);
        checkPreviews(10);
        // 单独比较无控制网、坐标轴及提示文字的场景区域，排除选中标记造成的差异。
        const auto surfacePixels = [&] {
            press(SDLK_6);
            auto image = pixels();
            press(SDLK_3);
            return image;
        };
        const auto baseSurface = surfacePixels();
        for (int i = 0; i < 3; ++i) press(SDLK_t);
        if (workshop_.transformMode != TransformMode::ControlPoint) throw std::runtime_error("control point mode missing");
        press(SDLK_PERIOD);
        for (int i = 0; i < 5; ++i) press(SDLK_m);
        press(SDLK_d);
        const auto controls = pixels();
        const auto movedSurface = surfacePixels();
        handle(Action::ButtonX);
        if (workshop_.transformMode != TransformMode::Weight) throw std::runtime_error("weight mode missing");
        for (int i = 0; i < 5; ++i) handle(Action::ButtonA);
        hud_ = hudText(level_, index_, levelIds.size(), workshop_, true);
        const auto weights = pixels();
        const auto weightedSurface = surfacePixels();
        if (changedPixels(controls, movedSurface) < 100 || changedPixels(weights, weightedSurface) < 100) {
            throw std::runtime_error("NURBS control net missing");
        }
        const int moved = changedPixels(baseSurface, movedSurface);
        const int weighted = changedPixels(movedSurface, weightedSurface);
        if (moved < 50 || weighted < 50) throw std::runtime_error("NURBS edit did not affect surface pixels");
        press(SDLK_6);
        selectFile(FileAction::SaveLevel);
        press(SDLK_SPACE);
        selectFile(FileAction::ExportObj);
        handle(Action::ButtonA);
        const auto saved = loadSavedLevel(exports_ / "custom_level.json");
        const auto& restored = saved.rooms.at(currentRoom()).decorations.back();
        const auto exported = ObjIO::loadObj(exports_ / "room_custom_002.obj");
        if (!restored.nurbs || restored.nurbs->weights != patch.nurbs->weights
            || restored.nurbs->controlPoints[6].y != patch.nurbs->controlPoints[6].y
            || exported.parts.back().count != tessellateNurbs(*patch.nurbs).size()) {
            throw std::runtime_error("workshop NURBS save or export failed");
        }
        std::cout << "NURBS control point/weight changed " << moved << " / " << weighted
                  << " scene pixels; saved JSON and exported " << exported.parts.back().count / 3 << " triangles\n";
        drawFrame();
    }

    int currentRoom() const { return level_.solver.spot(PushSolver::playerId).room; }

    bool lightInView() const {
        const auto& player = level_.solver.spot(PushSolver::playerId);
        const auto& room = level_.rooms.at(player.room);
        const auto clip = camera_.projection(static_cast<float>(Window::width) / Window::height) * camera_.view();
        for (const Vec3 tip : {Vec3{}, {1.04F, 0, 0}, {0, 1.04F, 0}, {0, 0, 1.04F}}) {
            auto p = room.point.vector + tip;
            if (player.flip) p.x = room.width - 1 - p.x;
            const auto coordinate = [&](int row) {
                return clip(row, 0) * p.x + clip(row, 1) * p.y + clip(row, 2) * p.z + clip(row, 3);
            };
            const float w = coordinate(3);
            if (std::abs(coordinate(0)) > 0.94F * w || std::abs(coordinate(1)) > 0.74F * w) return false;
        }
        return true;
    }

    void fitCamera() {
        const auto& room = level_.rooms.at(currentRoom());
        constexpr float aspect = static_cast<float>(Window::width) / Window::height;
        const auto mirrored = level_.solver.spot(PushSolver::playerId).flip;
        const auto space = mirrored ? roomMirror(room.width) : Mat4::identity();
        auto bounds = roomBounds(room, space);
        const bool lighting = workshop_.active && workshop_.tool == Tool::Light;
        if (lighting) {
            bounds.include(space.transformPoint(room.point.vector - Vec3{0.17F, 0.17F, 0.17F}));
            bounds.include(space.transformPoint(room.point.vector + Vec3{1.04F, 1.04F, 1.04F}));
        }
        // 上下留给标题和操作提示，横向预留工坊工具栏，切换模式时保持缩放不变。
        constexpr float horizontal = 1 - (PreviewLayout::left + PreviewLayout::width + 40) / 1024.0F;
        constexpr float vertical = 0.72F;
        camera_.fit(bounds.low, bounds.high, aspect * horizontal / vertical, vertical);
    }

    void updateHud() {
        hud_ = hudText(level_, index_, levelIds.size(), workshop_, window_.usingGamepad(), replay_.size(), toast_);
        window_.setTitle(hud_.windowTitle().c_str());
    }

    void clearMotion() {
        pendingMoves_.clear();
        animation_ = {};
        particles_.clear(level_.solver.isWin());
    }

    void changeLevel(std::size_t index) {
        auto next = index == customIndex ? std::move(custom_.value()) : readLevel(assets_, index);
        if (index_ != customIndex) {
            editedRooms_[index_] = std::move(level_.rooms);
        } else if (index != customIndex) {
            level_.solver.reset();
            custom_ = std::move(level_);
        }
        if (index == customIndex) {
            custom_.reset();
        } else if (!editedRooms_[index].empty()) {
            // 内置关重新读取原始网格，只保留原房间的装饰和灯光。
            auto& saved = editedRooms_[index];
            saved.resize(next.rooms.size());
            next.rooms = std::move(saved);
            next.syncRoomSizes();
        }
        level_ = std::move(next);
        index_ = index;
        clearMotion();
        camera_ = {};
        workshop_.enterRoom(level_);
        fitCamera();
    }

    void move(Vec dir) {
        const auto from = level_.solver.spot(PushSolver::playerId);
        moveInRoom(roomDirection(screenToGridDirection(dir, camera_.yaw()), from.flip));
    }

    void moveInRoom(Vec dir) {
        auto& solver = level_.solver;
        const auto from = solver.spot(PushSolver::playerId);
        const auto turn = solver.move(PushSolver::playerId, dir);
        animation_.animate(solver, turn, dir, camera_);
        particles_.onMove(level_, from, dir, turn);
        if (animation_.passage && animation_.passage->elapsed == 0) fitCamera();
    }

    void play(Action action) {
        switch (action) {
            case Action::Up: move({0, -1}); break;
            case Action::Down: move({0, 1}); break;
            case Action::Left: move({-1, 0}); break;
            case Action::Right: move({1, 0}); break;
            case Action::ButtonA:
            case Action::Confirm:
                if (level_.solver.isWin()) changeLevel(index_ + 1 < levelIds.size() ? index_ + 1 : 0);
                break;
            case Action::ButtonB:
            case Action::Undo:
                if (level_.solver.undo()) clearMotion();
                break;
            case Action::ButtonX:
            case Action::Reset:
                level_.solver.reset();
                clearMotion();
                break;
            default: break;
        }
    }

    void handle(Action action, bool repeat = false) {
        if (!replay_.empty()) {
            replay_.clear();
            notify("回放已停止");
            if (action == Action::Screenshot) screenshot_ = true;
            updateHud();
            return;
        }
        const int previous = currentRoom();
        const auto count = levelIds.size() + (index_ == customIndex || custom_.has_value());
        if (!workshop_.active) {
            const bool direction = action == Action::Up || action == Action::Down
                                || action == Action::Left || action == Action::Right;
            if (direction) {
                // 手动连按按顺序落地。长按重复事件不入队，防止松手后继续走。
                if (repeat && level_.solver.isWin()) return;
                if (animation_.moving()) {
                    if (!repeat && pendingMoves_.size() < 3) pendingMoves_.push_back(action);
                    return;
                }
            }
            if (action == Action::Start) action = Action::ResetCamera;
            if (action == Action::LeftShoulder) action = Action::PreviousLevel;
            if (action == Action::RightShoulder) action = Action::NextLevel;
            if (action == Action::Fit && window_.usingGamepad() && level_.solver.isWin()) action = Action::Replay;
        }
        if (animation_.passage && (action == Action::OrbitLeft || action == Action::OrbitRight
                                   || action == Action::ResetCamera)) return;
        switch (action) {
            case Action::Screenshot: screenshot_ = true; break;
            case Action::Replay:
                if (!workshop_.active) startReplay();
                break;
            case Action::PreviousLevel:
                changeLevel((index_ + count - 1) % count);
                break;
            case Action::NextLevel: changeLevel((index_ + 1) % count); break;
            case Action::Fit: fitCamera(); break;
            case Action::OrbitLeft: camera_.orbit(-0.17F, 0); break;
            case Action::OrbitRight: camera_.orbit(0.17F, 0); break;
            case Action::ToggleMode:
                pendingMoves_.clear();
                workshop_.active = !workshop_.active;
                break;
            case Action::ResetCamera:
                camera_ = {};
                fitCamera();
                break;
            default:
                if (workshop_.active) {
                    const auto previousTool = workshop_.tool;
                    const auto result = workshop_.edit(level_, action, camera_.yaw());
                    if (result == EditResult::NewLevel) {
                        custom_ = makeBlankLevel();
                        changeLevel(customIndex);
                    } else if (result == EditResult::ExecuteFile) {
                        executeFile(workshop_.fileAction);
                    } else if (result == EditResult::GridChanged) {
                        clearMotion();
                        if (workshop_.brush == Brush::Size) fitCamera();
                    } else if (result == EditResult::ResetCamera) {
                        camera_ = {};
                        fitCamera();
                    } else if (result == EditResult::Showcase) {
                        camera_ = OrbitCamera{0.20F, 0.71F};
                        fitCamera();
                    } else if (workshop_.tool == Tool::Light && previousTool != Tool::Light && !lightInView()) {
                        fitCamera();
                    }
                } else {
                    play(action);
                }
                break;
        }
        if (currentRoom() != previous) {
            workshop_.enterRoom(level_);
            if (!animation_.passage) fitCamera();
        }
        updateHud();
    }
};

}

int main(int argc, char** argv) {
    try {
        bool smoke = false;
        bool headless = false;
        std::size_t level = 0;
        for (int i = 1; i < argc; ++i) {
            const std::string_view arg(argv[i]);
            if (arg == "--level" && i + 1 < argc) level = levelIndex(argv[++i]);
            else if (arg == "--headless-smoke" && !smoke) headless = true;
            else if (arg == "--smoke-render" && !headless) smoke = true;
            else throw std::runtime_error("Usage: parabrick3d [--level number|id] [--headless-smoke|--smoke-render]");
        }
        const auto assets = assetsDirectory(argv[0]);
        if (headless) headlessSmoke(assets);
        else Simulator(assets, level).run(smoke);
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "ParaBrick 3D: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
