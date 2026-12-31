#include "gameplay/LevelLoader.hpp"
#include "renderer/HudFont.hpp"
#include "renderer/HudText.hpp"
#include "scene/Animation.hpp"

#undef NDEBUG
#include <cassert>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <set>

namespace {

using namespace parabrick;
using namespace parabox;
using State = std::vector<Spot>;

State state(const PushSolver& solver) {
    State result;
    for (const auto& entity : solver.entities()) result.push_back(entity.spot);
    return result;
}

const std::map<char, Vec> directions{{'W', {0, -1}}, {'S', {0, 1}}, {'A', {-1, 0}}, {'D', {1, 0}}};

struct Solution {
    std::string_view id;
    int entries, exits, sameRoomPassages, flips;
    int crateTransfers, nestedBoxTransfers;
    std::string_view moves;
};

// 用 PushSolver 广度优先求解，按屏幕方向回放。跨房搬运区分普通货箱和可进入的箱子。
constexpr std::array<Solution, 21> solutions{{
    // 关卡 ID                     进、出、同房穿越、镜像、货箱跨房、嵌套箱跨房
    {"l01-enter-two-sides",       2, 2, 0, 0, 1, 0,
     "DSSDSDWWWWSAWDDWDDSSASSAAASS"},
    {"l02-separate",              1, 1, 0, 0, 0, 0,
     "DDDWWAAASAAWWDDSAASS"},
    {"l03-round-corners",         4, 4, 0, 0, 0, 0,
     "AWWASSSAADDWDSSSSAADDDDDWWDDSSAAWWWWDWAAWWSDSASSDD"},
    {"l04-elbow-finish-idiom",    1, 1, 0, 0, 0, 0,
     "ASSAAASAAWDDWDSSDDDWW"},
    {"l05-enter",                 2, 2, 0, 0, 2, 0,
     "DWWWAWDDDDDDSDWWWWSSSSSSAAAA"},
    {"l06-exit-all-sides",        3, 3, 0, 0, 0, 0,
     "WWDSDDAASSWWAADSDWAA"},
    {"l07-carry",                 1, 1, 0, 0, 2, 0,
     "AAWASDDSAAWASSSSDSAASAAWDDDDDWD"},
    {"l08-turn-around",           1, 1, 0, 0, 2, 0,
     "AWWWAAWDWDSSSSDSAWWWDDWAWASSSSDSAAAASAAWDDDDDDDWD"},
    {"l09-load-elbow",            1, 1, 0, 0, 2, 0,
     "AWWDWDSASDWWDSSDSAASAWWWWAWDDDDDDDDWWSSAAAAAAW"},
    {"l10-pack",                  1, 2, 0, 0, 0, 2,
     "DSSDSAAWWASSSSASDWDSDSSAWWWAASS"},
    {"l11-narrow-door-two-deep",  3, 3, 0, 0, 3, 0,
     "DDWWSAASSSSDWADDDSSSAAASAWWAAWDSSSASDDWWWAWDDSDWWWWWWSSSSAAS"
     "SSSSADWWWAAWW"},
    {"l12-ref",                   2, 2, 4, 0, 0, 0,
     "DSSDDAASSDSSWWWWWWAAAWWWAADDDDDWW"},
    {"l13-cannon",                1, 1, 2, 0, 0, 0,
     "DDSSSWAAAAAAAADDDDWW"},
    {"l14-ref-turn-around",       0, 2, 2, 0, 0, 0,
     "AWWWAWDDDAAAAWWDDDWWSDSAAAWASSSASDDAWWWAAWWWDDDWWDSAAAAWA"},
    {"l15-nest-ref",              2, 2, 0, 0, 0, 1,
     "AADWWWASSSDSAWWASSSWWDDDDWDDAAAWW"},
    {"l16-ref-carry-simple",      1, 2, 1, 0, 0, 2,
     "AAAAWDDSSSDWDSSSSDDSAAAAWASSWDDDWWWWWASDDDSD"},
    {"l17-flip-first",            0, 2, 2, 2, 0, 0,
     "AAASSSWWDDDDSDDAADWWDDDDSAWAAWWWDWW"},
    {"l18-flip-ref-maze",         2, 2, 4, 4, 0, 0,
     "DSDDDWDWDDWDDSSSDDAAAAAWWWAASSSSWWWAAASSAAADSDWS"},
    {"l19-flip-elbows",           3, 4, 4, 6, 0, 2,
     "ASAADSSSSAWDDDWDSSSSAAAADWDDDDWDSSSSDDDSS"},
    {"l20-flip-ref-basket",       2, 4, 1, 5, 0, 2,
     "SSWAWWDWDSSSSAWDWASAWDDWAAADDWASSASDDSDWWWWWSSSSSSDWAAAASAAW"
     "DWDDSSSSSSSWWWWWWAWASASDWDDSADSSSSSWWWWWAAWASSDDDDS"},
    {"l21-gallery",               1, 0, 0, 0, 1, 0, "DDSDWWWWWDW"},
}};
static_assert(solutions.size() == levelIds.size());

void checkUtf8(const HudFont& font) {
    std::string_view text = "A·关\U00020000";
    for (const auto codepoint : std::u32string_view(U"A·关\U00020000")) {
        assert(nextCodepoint(text) == codepoint);
    }
    assert(text.empty());
    for (std::string_view invalid : {"\x80", "\xc0\xaf", "\xe0\x80\x80", "\xed\xa0\x80",
                                     "\xf0\x80\x80\x80", "\xf4\x90\x80\x80", "\xff", "\xe4\xb8"}) {
        while (!invalid.empty()) assert(nextCodepoint(invalid) == U'?');
    }
    std::string_view broken = "\xe4\xb8X";
    assert(nextCodepoint(broken) == U'?' && nextCodepoint(broken) == U'X');
    assert(font.glyph(0x10ffff).codepoint == U'?');
    for (char32_t c = 32; c <= 126; ++c) assert(font.glyph(c).codepoint == c);
    assert(font.measure("关 关", 26) == font.measure("关", 26) * 2 + font.measure(" ", 26));
}

void checkGlyphs(const HudFont& font, std::string_view text) {
    while (!text.empty()) {
        const auto first = text.front();
        const auto codepoint = nextCodepoint(text);
        assert(codepoint != U'?' || first == '?');
        const auto& g = font.glyph(codepoint);
        assert(g.codepoint == codepoint);
        if (codepoint == U' ') continue;
        bool visible = false;
        for (int y = g.y; y < g.y + g.height; ++y) {
            for (int x = g.x; x < g.x + g.width; ++x) visible |= font.pixels[y * font.width + x] != 0;
        }
        assert(visible);
    }
}

void checkLine(const HudFont& font, std::string_view text, int size, int center, int top, int bottom) {
    const float scale = static_cast<float>(size) / font.pixelSize;
    const float baseline = center + std::round((font.ascent - font.lineHeight * 0.5F) * scale);
    while (!text.empty()) {
        const auto& g = font.glyph(nextCodepoint(text));
        if (!g.height) continue;
        const float y = baseline - std::round(g.bearingY * scale);
        assert(y >= top && y + std::round(g.height * scale) <= bottom);
    }
}

void checkPreviews(const HudFont& font, const Workshop& workshop) {
    using Layout = PreviewLayout;
    const int count = workshop.previewCount();
    if (!workshop.active || (workshop.tool != Tool::Level && workshop.tool != Tool::Model)) {
        assert(!count);
        return;
    }
    assert(count == (workshop.tool == Tool::Level ? 8 : 10));
    static_assert(Layout::bottom(8) == 607);
    static_assert(Layout::bottom(10) <= 665);
    assert(Layout::top > 96 && Layout::bottom(count) < 680);
    assert(Layout::left >= 0 && Layout::left + Layout::width <= 1024);
    assert(Layout::iconX > Layout::left && Layout::iconX + Layout::iconSize(count) < Layout::labelX);
    const auto title = Layout::title(workshop.tool);
    checkGlyphs(font, title);
    checkLine(font, title, Layout::fontSize, Layout::top + 21, Layout::top, Layout::firstRow);
    assert(font.measure(title, Layout::fontSize) + 32 <= Layout::width);
    int lastBottom = Layout::firstRow;
    for (int row = 0; row < count; ++row) {
        const auto label = Layout::label(workshop.tool, row);
        const int center = Layout::centerY(row, count);
        const int half = Layout::halfRow(count);
        assert(center - half >= lastBottom && center + half < Layout::bottom(count));
        assert(Layout::iconSize(count) <= 50);
        checkGlyphs(font, label);
        checkLine(font, label, Layout::fontSize, center, center - half + 2, center + half - 2);
        assert(Layout::labelX + font.measure(label, Layout::fontSize) < Layout::left + Layout::width - 8);
        lastBottom = center + half;
    }
}

void checkHud(const HudFont& font, Level level, std::size_t index) {
    static const std::map<std::string, std::string> names{
        {"yard", "外廊"}, {"workroom", "工坊室"}, {"hall", "前室"}, {"station", "里室"},
        {"loop", "环室"}, {"vault", "内库"}, {"upturn", "上弯室"}, {"downturn", "下弯室"},
        {"gallery", "主展厅"}, {"sanctum", "秘境"}
    };
    const auto number = (index < 9 ? "0" : "") + std::to_string(index + 1);
    const bool custom = level.id == "custom";
    if (!custom) assert(level.id.substr(0, 4) == "l" + number + "-");
    Workshop workshop;
    workshop.enterRoom(level);
    const auto checkDevice = [&](bool gamepad) {
        const auto hud = hudText(level, index, levelIds.size(), workshop, gamepad);
        if (custom) assert(hud.progress.empty() && hud.title == "自建关卡");
        else assert(hud.progress == "第 " + number + "/" + std::to_string(levelIds.size()) + " 关");
        assert(hud.room == level.rooms.at(level.solver.spot(0).room).displayName);
        checkGlyphs(font, hud.windowTitle());
        checkGlyphs(font, hud.help);
        checkLine(font, hud.progress, 26, 52, 24, 80);
        checkLine(font, hud.title, 26, 52, 24, 80);
        checkLine(font, hud.mode, 22, 46, 24, 60);
        checkLine(font, hud.room, 22, 46, 24, 60);
        checkLine(font, hud.detail, 20, 74, 60, 96);
        assert(hud.title == level.title && hud.solved == level.solver.isWin());
        assert(hud.banner.empty() == (workshop.active || !hud.solved));
        if (workshop.active) {
            assert(hud.mode.find("工坊") == 0 && !hud.shortcuts.empty());
            assert(hud.shortcuts == (gamepad ? "L1/R1 切工具   Y 居中   选择键 游玩"
                                             : "1 建关   2 建模   3 变换   4 材质   5 光源   6 存取   Tab 游玩"));
            if (workshop.tool == Tool::Level) {
                const auto& grid = level.solver.room(level.solver.spot(0).room);
                assert(hud.detail == "尺寸 " + std::to_string(grid.width) + "×" + std::to_string(grid.height)
                                   + "    光标 " + std::to_string(workshop.cursor.x) + "，" + std::to_string(workshop.cursor.y));
                if (workshop.brush == Brush::Size) {
                    assert(hud.mode == "工坊 · 建关 · 尺寸");
                    assert(hud.help == (gamepad ? "左右 调宽   上下 调高   X 换画笔   开始键 新建空图"
                                                : "A/D 调宽   W/S 调高   T 换画笔   V 新建空图"));
                } else {
                    assert(hud.help == (gamepad ? "十字键 移动   X 换画笔   A 放置   B 擦除   开始键 新建空图"
                                                : "WASD 移动   T 换画笔   空格 放置   Z 擦除   V 新建空图"));
                }
            } else if (workshop.tool == Tool::Model) {
                if (gamepad) {
                    const auto& room = level.rooms.at(level.solver.spot(0).room);
                    assert(hud.help == (room.decorations.empty() ? "十字键 移动   X 换物体   A 放置   B 删除   开始键 陈列"
                                                                 : "十字键 移动   X 换物体   A 放置   B 删除   开始键 选中"));
                } else {
                    assert(hud.help == "WASD 移动   T 换物体   空格 放置   Z 删除   . 选中   V 陈列");
                }
            } else if (workshop.tool == Tool::File) {
                assert(hud.mode == "工坊 · 存取");
                assert(hud.help == (gamepad ? "上下 选择   X 下一项   A 执行" : "W/S 选择   T 下一项   空格 执行"));
            } else if (workshop.tool != Tool::Light || !workshop.lightPower()) {
                assert(hud.help.find(gamepad ? "B/A" : "N/M") != std::string_view::npos);
                assert(hud.help.find("空格") == std::string_view::npos);
            }
            if (workshop.tool == Tool::Material) {
                assert(hud.help.find(gamepad ? "X 换纹理" : "T 换纹理") != std::string_view::npos);
                const auto& room = level.rooms.at(level.solver.spot(0).room);
                const auto& material = workshop.selected(room)->material;
                assert(hud.mode == "工坊 · 材质 · " + colorName(finishes, material.color)
                                 + " · " + textureNames.at(static_cast<std::size_t>(material.texture)));
            }
            checkGlyphs(font, hud.shortcuts);
            checkLine(font, hud.help, 20, 701, 680, 716);
            checkLine(font, hud.shortcuts, 18, 730, 716, 750);
            assert(font.measure(hud.shortcuts, 18) + 40 <= 972);
            for (const auto& text : {hud.mode, hud.room, hud.detail}) {
                assert(text.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") == std::string::npos);
            }
        } else {
            assert(hud.shortcuts.empty());
            if (gamepad) {
                assert(hud.help == (hud.solved ? "十字键 移动   B 撤销   X 重置   Y 回放   L1/R1 切关   选择键 工坊"
                                               : "十字键 移动   B 撤销   X 重置   L1/R1 切关   选择键 工坊"));
            } else {
                assert(hud.help == "WASD 移动   Z 撤销   R 重置   [ ] 切关   H 回放   P 截屏   Tab 工坊");
            }
            checkLine(font, hud.help, 22, 721, 697, 745);
        }
        for (const auto text : {hud.help, hud.shortcuts, hud.banner}) {
            assert(text.find("或") == std::string_view::npos);
            if (gamepad) {
                for (auto key : {"WASD", "N/M", "Tab", "空格", "A/D", "W/S", ". 选中"}) {
                    assert(text.find(key) == std::string_view::npos);
                }
            } else {
                for (auto key : {"B", "X", "Y", " A ", "开始键", "选择键", "肩键", "十字键"}) {
                    assert(text.find(key) == std::string_view::npos);
                }
            }
        }
        if (!hud.banner.empty()) {
            checkGlyphs(font, hud.banner);
            checkLine(font, hud.banner, 26, 52, 24, 80);
            if (index + 1 == levelIds.size()) {
                assert(hud.banner == (gamepad ? "全部通关！按 A 重玩" : "全部通关！按 空格 重玩"));
            } else {
                assert(hud.banner == (gamepad ? "已通关！按 A 进下一关" : "已通关！按 空格 进下一关"));
            }
            if (!gamepad) assert(hud.banner.find('A') == std::string_view::npos);
        }
        const int helpWidth = font.measure(hud.help, workshop.active ? 20 : 22);
        assert(helpWidth > 0 && helpWidth + 40 <= 972);
        const int titleWidth = font.measure(hud.title, 26);
        assert(titleWidth > 0);
        const int leftEdge = 46 + (custom ? 0 : font.measure(hud.progress, 26) + 18) + titleWidth + 20;
        for (const auto& room : level.rooms) {
            assert(room.displayName == names.at(room.name));
            checkGlyphs(font, room.displayName);
            checkLine(font, room.displayName, 22, 46, 24, 60);
            const int row = font.measure(hud.mode, 22) + 20 + font.measure(room.displayName, 22);
            const int rightEdge = 980 - std::max(row, font.measure(hud.detail, 20)) - 18;
            assert(rightEdge - leftEdge >= 24);
            if (!hud.banner.empty()) {
                const int width = font.measure(hud.banner, 26) + 40;
                const int x = (1024 - width) / 2;
                assert(x > leftEdge && x + width < rightEdge);
            }
        }
    };
    const auto check = [&] {
        checkPreviews(font, workshop);
        checkDevice(false);
        checkDevice(true);
    };
    check();
    workshop.active = true;
    const auto edit = [&](Action action) { workshop.edit(level, action); };
    for (const auto name : brushNames) {
        assert(hudText(level, index, levelIds.size(), workshop).mode == std::string("工坊 · 建关 · ") + name);
        check();
        if (custom && workshop.brush == Brush::Size) {
            assert(level.resizeRoom(4, 4));
            workshop.cursor = {12, 10};
            check();
        }
        edit(Action::NextItem);
    }
    edit(Action::ModelTool);
    check();
    for (const auto kind : objectKinds) {
        edit(Action::Confirm);
        assert(hudText(level, index, levelIds.size(), workshop).mode.find(objectName(kind)) != std::string::npos);
        check();
        edit(Action::NextItem);
    }
    edit(Action::TransformTool);
    for (int i = 0; i < 5; ++i) {
        edit(Action::Left);
        check();
        edit(Action::NextItem);
    }
    edit(Action::MaterialTool);
    for (std::size_t i = 0; i < finishes.size(); ++i) {
        for (std::size_t j = 0; j < textureNames.size(); ++j) {
            check();
            edit(Action::NextItem);
        }
        edit(Action::Right);
    }
    edit(Action::LightTool);
    for (int i = 0; i < 4; ++i) {
        check();
        if (i % 2) {
            for (std::size_t j = 0; j < lightColors.size(); ++j) {
                edit(Action::Right);
                check();
            }
        }
        edit(Action::NextItem);
    }
    edit(Action::FileTool);
    using Layout = PreviewLayout;
    checkGlyphs(font, Layout::title(Tool::File));
    assert(Layout::bottom(fileActions.size()) < 632);
    for (std::size_t row = 0; row < fileActions.size(); ++row) {
        assert(static_cast<std::size_t>(workshop.fileAction) == row);
        check();
        const auto label = Layout::label(Tool::File, row);
        checkGlyphs(font, label);
        const auto center = Layout::centerY(row, fileActions.size());
        checkLine(font, label, 20, center, center - 25, center + 25);
        assert(font.measure(label, 20) + 32 <= Layout::width);
        edit(Action::NextItem);
    }
    for (const bool gamepad : {false, true}) {
        for (const auto* message : {"已保存：exports/custom_level.json", "已读取：exports/custom_level.json",
                                    "已导入：crystal.obj", "已导出：exports/room_custom_001.obj",
                                    "已截屏：exports/shot_001.png", "尚无已保存关卡", "暂无步数可回放",
                                    "回放完成", "回放已停止", "未找到 OBJ 模型", "外部模型 PNG JSON MTL",
                                    "读取失败，请检查关卡和模型文件", "导入失败，请检查 OBJ 和 MTL 文件",
                                    "写入失败，请检查目录权限和存储空间", "截屏失败，请检查目录权限和存储空间"}) {
            const auto hud = hudText(level, index, levelIds.size(), workshop, gamepad, 0, message);
            assert(hud.toast == message && font.measure(hud.toast, 20) <= 592);
            checkGlyphs(font, hud.toast);
            checkLine(font, hud.toast, 20, 652, 634, 670);
        }
        const auto replay = hudText(level, index, levelIds.size(), {}, gamepad, 120);
        assert(replay.banner.empty() && replay.help == "按任意键结束回放");
        checkGlyphs(font, replay.mode);
        checkGlyphs(font, replay.help);
        checkLine(font, replay.help, 22, 721, 697, 745);
    }
}

bool close(float a, float b) {
    return std::abs(a - b) < 0.00001F;
}

void checkContact(const Pose& pose) {
    float extent = 0;
    for (int i = 0; i < 3; ++i) extent += std::abs(pose.rotation(1, i)) * 0.5F;
    assert(close(pose.center.y, extent * pose.scale.y));
}

void checkOrientation(const Mat4& pose) {
    assert((pose * pose.transpose()).values == Mat4::identity().values);
    const Vec3 right{pose(0, 0), pose(1, 0), pose(2, 0)};
    const Vec3 up{pose(0, 1), pose(1, 1), pose(2, 1)};
    const Vec3 forward{pose(0, 2), pose(1, 2), pose(2, 2)};
    assert(dot(cross(right, up), forward) == 1);
    for (float v : pose.values) assert(v == std::round(v));
}

void checkMotion(PushSolver solver) {
    Animation animation;
    const auto step = [&](Vec dir) {
        const auto turn = solver.move(PushSolver::playerId, dir);
        animation.animate(solver, turn, dir, {});
        return turn.has_value();
    };
    const auto player = [&] { return animation.pose(0, solver.spot(0)); };
    const Vec3 start = player().center;
    for (const auto& pair : directions) {
        const Vec dir = pair.second;
        assert(step(dir));
        const auto pivot = start + position(dir) * 0.5F - Vec3{0, 0.5F, 0};
        for (int i = 1; i <= 4; ++i) {
            animation.advance(Animation::rollDuration / 4);
            const auto pose = player();
            checkContact(pose);
            const auto offset = pose.center - pivot;
            assert(close(dot(offset, offset), 0.5F));
            if (i == 2) {
                assert(close(pose.center.x, pivot.x) && close(pose.center.z, pivot.z));
                assert(close(pose.center.y, std::sqrt(0.5F)));
                assert(close(pose.rotation(0, 1), dir.x * pose.center.y));
                assert(close(pose.rotation(2, 1), dir.y * pose.center.y));
            }
        }
        const auto landed = player();
        assert(landed.center.x == start.x + dir.x && landed.center.z == start.z + dir.y);
        assert(landed.center.y == 0.5F);
        checkOrientation(landed.rotation);
        assert(landed.rotation(0, 1) == dir.x && landed.rotation(2, 1) == dir.y);
        assert(step({-dir.x, -dir.y}));
        animation.advance(Animation::rollDuration);
        assert(player().rotation.values == Mat4::identity().values);
    }

    assert(step({-1, 0}));
    animation.advance(Animation::rollDuration / 2);
    assert(!step({-1, 0}));
    const auto initial = player();
    assert(initial.center.x == start.x - 1 && initial.rotation(0, 1) == -1);
    animation.advance(Animation::bumpDuration / 2);
    const auto tilt = player();
    checkContact(tilt);
    const auto delta = tilt.rotation * initial.rotation.transpose();
    assert(close(delta(0, 1), -std::sin(0.244346F)));
    assert(tilt.center.x < initial.center.x);
    animation.advance(Animation::bumpDuration / 2);
    assert(player().center.x == initial.center.x && player().rotation.values == initial.rotation.values);

    assert(step({1, 0}));
    animation.advance(Animation::rollDuration / 2);
    assert(step({0, -1}));
    assert(player().rotation.values == Mat4::identity().values && player().center.x == start.x);
    animation.advance(Animation::rollDuration);
    assert(player().rotation(2, 1) == -1);
}

void checkProjection() {
    for (int height : {5, 7}) {
        const auto projection = previewProjection(7, height);
        assert(close(projection(0, 0) * -0.5F + projection(0, 3), -1));
        assert(close(projection(0, 0) * 6.5F + projection(0, 3), 1));
        assert(close(projection(1, 2) * -0.5F + projection(1, 3), height / 7.0F));
        assert(close(projection(1, 2) * (height - 0.5F) + projection(1, 3), -height / 7.0F));
        assert(projection(0, 1) == 0 && projection(1, 1) == 0 && projection(3, 3) == 1);
    }
}

void checkWallCutaway(const Level& level, std::size_t index) {
    for (const auto& room : level.rooms) {
        for (int row = 0; row < room.height; ++row) assert(room.wallHeight(row) == 3.0F);
    }
    const auto& grid = level.solver.room(level.solver.spot(0).room);
    const float height = parabrick::Room::wallHeight();
    OrbitCamera camera;
    camera.fit({-0.54F, -0.33F, -0.54F}, {grid.width - 0.46F, height, grid.height - 0.46F}, 4.0F / 3, 0.66F);
    if (index == 2) {
        // 第三关的内墙侧棱在默认视角下会挡住相邻主角。
        assert(wallOccludesFloor(grid, {5, 5}, camera.wallProjection(grid.width, height, false)));
    }
    if (index > 1) return;
    camera.orbit(-camera.yaw(), 0);
    const auto fromSouth = camera.wallProjection(grid.width, height, false);
    if (index == 1) {
        assert(wallOccludesFloor(grid, {3, 7}, fromSouth) && wallOccludesFloor(grid, {3, 8}, fromSouth));
        camera.orbit(0, 0.4F);
        const auto steep = camera.wallProjection(grid.width, height, false);
        assert(wallOccludesFloor(grid, {3, 7}, steep) && !wallOccludesFloor(grid, {3, 8}, steep));
        return;
    }
    const Vec south{3, grid.height - 1}, north{3, 0};
    assert(wallOccludesFloor(grid, south, fromSouth));
    assert(!wallOccludesFloor(grid, north, fromSouth));
    assert(!wallOccludesFloor(grid, {0, 3}, fromSouth));
    camera.orbit(3.14159265F, 0);
    const auto fromNorth = camera.wallProjection(grid.width, height, false);
    assert(!wallOccludesFloor(grid, south, fromNorth));
    assert(wallOccludesFloor(grid, north, fromNorth));
    camera.orbit(-1.57079633F, 0);
    for (bool mirrored : {false, true}) {
        const auto ray = camera.wallProjection(grid.width, height, mirrored);
        assert(wallOccludesFloor(grid, {0, 3}, ray) == mirrored);
        assert(wallOccludesFloor(grid, {grid.width - 1, 3}, ray) != mirrored);
    }
}

void checkPassage(Animation& animation, const OrbitCamera& camera, Spot to) {
    const auto& passage = *animation.passage;
    const auto from = passage.from;
    const auto before = passage.arrival(camera);
    assert((before.distance() > camera.distance()) == passage.entering);
    assert(passage.amount() == 0);
    animation.advance(Passage::duration * 0.5F);
    const auto midway = passage.arrival(camera);
    assert(passage.amount() == 0.5F);
    assert(close(midway.distance(), (before.distance() + camera.distance()) * 0.5F));
    for (const auto& view : {passage.previousCamera, before, midway}) {
        assert(view.yaw() == camera.yaw() && view.pitch() == camera.pitch());
    }
    const auto leaving = animation.visiblePose(0, to, from.room, true);
    const auto arriving = animation.visiblePose(0, to, to.room);
    assert(leaving && arriving && close(leaving->scale.y, 0.6F) && close(arriving->scale.y, 0.6F));
    checkContact(*leaving);
    checkContact(*arriving);
    animation.advance(Passage::duration * 0.5F);
    assert(!animation.passage);
    checkOrientation(animation.pose(0, to).rotation);
}

void checkGallery(const Level& level) {
    assert(level.title == "图形学展厅" && level.rooms.size() == 2);
    const auto& gallery = level.rooms[0];
    const auto& sanctum = level.rooms[1];
    assert(gallery.name == "gallery" && gallery.width == 9 && gallery.height == 7);
    assert(sanctum.name == "sanctum" && sanctum.width == 5 && sanctum.height == 5);
    const auto& entities = level.solver.entities();
    assert(entities.size() == 3 && entities[1].inside < 0 && entities[2].inside == 1);
    const auto& grid = level.solver.room(1);
    assert(level.solver.room(0).boxGoals.empty() && level.solver.room(0).playerGoals.empty());
    assert(grid.exitBox == 2 && grid.boxGoals.size() == 1 && grid.playerGoals.size() == 1);
    std::set<MeshKind> kinds;
    std::set<TextureKind> textures;
    std::set<std::string> models;
    int surfaces = 0;
    for (const auto& object : gallery.decorations) {
        kinds.insert(object.mesh);
        if (object.mesh >= MeshKind::Cube && object.mesh <= MeshKind::Frustum) {
            textures.insert(object.material.texture);
        }
        if (object.mesh == MeshKind::CustomObj) {
            assert(object.geometry);
            models.insert(object.customMesh);
        }
        if (object.mesh == MeshKind::Nurbs) {
            assert(object.nurbs && object.transform.scale.x >= 2 && object.transform.scale.z >= 2);
            ++surfaces;
        }
    }
    for (const auto kind : objectKinds) assert(kinds.count(kind));
    for (const auto kind : {TextureKind::Stone, TextureKind::Tile, TextureKind::WoodCrate, TextureKind::BrushedMetal}) {
        assert(textures.count(kind));
    }
    assert(models.count("assets/models/crystal.obj") && models.count("assets/models/pillar.obj"));
    assert(surfaces == 2 && gallery.decorations[0].nurbs && gallery.decorations[1].nurbs);
    const auto& weights = gallery.decorations[1].nurbs->weights;
    assert(*std::min_element(weights.begin(), weights.end()) == 0.35F);
    assert(*std::max_element(weights.begin(), weights.end()) == 4.2F);
    bool crystal = false, surface = false;
    for (const auto& object : sanctum.decorations) {
        crystal |= object.customMesh == "assets/models/crystal.obj" && object.geometry && object.material.emission > 0;
        surface |= object.mesh == MeshKind::Nurbs && object.nurbs;
    }
    assert(crystal && surface);
}

void checkMirror(PushSolver solver) {
    Animation animation;
    const OrbitCamera camera{-0.81F, 0.73F};
    const auto original = state(solver);
    // 从右侧出口镜像到箱左边，按屏幕向左重新进入同一间房。
    for (const char key : std::string_view("DSSDDA")) {
        const auto dir = roomDirection(directions.at(key), solver.spot(0).flip);
        const auto turn = solver.move(0, dir);
        assert(turn);
        animation.animate(solver, turn, dir, camera);
        if (solver.stepCount() <= 4) {
            animation.advance(Animation::rollDuration);
            continue;
        }
        const bool entering = solver.stepCount() == 6;
        assert(animation.passage && animation.passage->entering == entering);
        assert(solver.spot(0).flip == !entering);
        assert(solver.spot(0).room == animation.passage->from.room);
        assert((solver.spot(0).cell == Vec{entering ? 8 : 2, 4}));
        checkPassage(animation, camera, solver.spot(0));
    }
    while (solver.stepCount()) assert(solver.undo());
    assert(state(solver) == original);
}

}

int main(int argc, char** argv) {
    std::filesystem::path directory;
    std::optional<HudFont> font;
    if (argc > 1) {
        directory = argv[1];
    } else {
        const auto assets = assetsDirectory(argv[0]);
        directory = assets / "levels";
        font.emplace(assets);
        checkUtf8(*font);
        auto custom = makeBlankLevel();
        checkHud(*font, custom, levelIds.size());
        assert(custom.paint({4, 3}, Brush::PlayerGoal) && custom.solver.isWin());
        checkHud(*font, custom, levelIds.size());
    }
    checkProjection();
    for (std::size_t index = 0; index < levelIds.size(); ++index) {
        const auto id = levelIds[index];
        const auto& solution = solutions[index];
        assert(solution.id == id && !solution.moves.empty());
        const auto file = directory / (std::string(id) + ".json");
        auto level = loadLevel(file);
        if (id == "l21-gallery") {
            assert(solution.moves.size() >= 6 && solution.moves.size() <= 14);
            checkGallery(level);
        }
        checkWallCutaway(level, index);
        const auto source = nlohmann::json::parse(std::ifstream(file));
        assert(level.decoration == source.at("decoration"));
        if (font) {
            assert(source.at("status") == "verified");
            checkGlyphs(*font, source.at("intent").get<std::string>());
            checkHud(*font, level, index);
        }
        auto& solver = level.solver;
        assert(!solver.isWin());
        if (index == 0) checkMotion(solver);
        if (id == "l17-flip-first") checkMirror(solver);
        for (const auto& entity : solver.entities()) {
            if (entity.inside >= 0) assert(entity.movable);
        }
        std::vector<State> states;
        std::set<int> visited{solver.spot(0).room};
        int entries = 0, exits = 0, sameRoomPassages = 0, flips = 0;
        int crateTransfers = 0, nestedBoxTransfers = 0;
        bool pushedRoom = false;
        const OrbitCamera camera{0.57F, 0.85F};
        Animation animation;
        for (const char key : solution.moves) {
            states.push_back(state(solver));
            const auto from = solver.spot(0);
            const auto dir = roomDirection(screenToGridDirection(directions.at(key), camera.yaw()), from.flip);
            const auto turn = solver.move(PushSolver::playerId, dir);
            assert(turn && solver.stepCount() == states.size());
            animation.animate(solver, turn, dir, camera);
            const auto to = solver.spot(0);
            visited.insert(to.room);
            const bool transfer = from.room != to.room || from.flip != to.flip || !(from.cell + dir == to.cell);
            assert(animation.passage.has_value() == transfer);
            if (transfer) {
                if (animation.passage->entering) ++entries;
                else ++exits;
                if (from.room == to.room) ++sameRoomPassages;
                if (from.flip != to.flip) ++flips;
                checkPassage(animation, camera, to);
            } else {
                animation.advance(Animation::rollDuration * 0.5F);
                checkContact(animation.pose(0, to));
            }
            for (const auto& change : *turn) {
                if (!change.entity) continue;
                const auto box = animation.pose(change.entity, change.to);
                assert(box.rotation.values == Mat4::identity().values);
                const bool changedRoom = change.from.room != change.to.room;
                if (solver.entities()[change.entity].inside < 0) {
                    if (changedRoom) ++crateTransfers;
                    continue;
                }
                pushedRoom = true;
                if (changedRoom) ++nestedBoxTransfers;
                if (transfer) continue;
                // 自引用出口也可能让箱子在同一房间内跨格或翻转。
                if (changedRoom || change.from.flip != change.to.flip || !(change.from.cell + dir == change.to.cell)) {
                    const auto leaving = animation.visiblePose(change.entity, change.to, change.from.room);
                    assert(leaving && leaving->scale.y < 1 && box.scale.y < 1);
                    continue;
                }
                const auto center = position(change.from.cell) + position(dir) * std::sqrt(0.5F);
                assert(close(box.center.x, center.x) && close(box.center.z, center.z));
                assert((dir.x ? box.scale.x : box.scale.z) < 1);
            }
            animation.advance(0.20F);
            checkOrientation(animation.pose(0, to).rotation);
        }
        assert(solver.isWin());
        const auto finalState = state(solver);
        auto replay = solver;
        replay.reset();
        assert(replay.moveDirs().empty());
        for (auto direction : solver.moveDirs()) assert(replay.move(0, direction));
        assert(replay.isWin() && state(replay) == finalState && replay.moveDirs() == solver.moveDirs());
        if (font) checkHud(*font, level, index);
        assert(visited.size() == level.rooms.size());
        assert(pushedRoom == (id != "l01-enter-two-sides"));
        assert(entries == solution.entries && exits == solution.exits);
        assert(sameRoomPassages == solution.sameRoomPassages && flips == solution.flips);
        assert(crateTransfers == solution.crateTransfers && nestedBoxTransfers == solution.nestedBoxTransfers);
        while (!states.empty()) {
            assert(solver.undo());
            assert(!solver.isWin() && state(solver) == states.back());
            states.pop_back();
            assert(solver.stepCount() == states.size());
            assert(solver.moveDirs().size() == states.size());
        }
        assert(solver.stepCount() == 0 && !solver.undo());
        std::cout << id << " solved and undone in " << solution.moves.size() << " moves\n";
    }
}
