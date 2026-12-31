#include "gameplay/LevelLoader.hpp"
#include "scene/Nurbs.hpp"
#include "scene/ObjIO.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>

namespace parabrick {
namespace {

using Json = nlohmann::json;
namespace fs = std::filesystem;
using Indices = std::map<std::string, int>;

void require(bool valid, const std::string& message) {
    if (!valid) throw std::runtime_error(message);
}

std::string identifier(const Json& value) {
    const auto& id = value.get_ref<const std::string&>();
    require(!id.empty() && id.front() >= 'a' && id.front() <= 'z'
            && id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == std::string::npos,
            "invalid id: " + id);
    return id;
}

std::string roomDisplayName(const std::string& id) {
    if (id == "yard") return "外廊";
    if (id == "workroom") return "工坊室";
    if (id == "hall") return "前室";
    if (id == "station") return "里室";
    if (id == "loop") return "环室";
    if (id == "vault") return "内库";
    if (id == "upturn") return "上弯室";
    if (id == "downturn") return "下弯室";
    if (id == "gallery") return "主展厅";
    if (id == "sanctum") return "秘境";
    return id;
}

int lookup(const Indices& indices, const Json& value) {
    const auto id = identifier(value);
    const auto it = indices.find(id);
    require(it != indices.end(), "unknown reference: " + id);
    return it->second;
}

int coordinate(const Json& value) {
    require(value.is_number_integer() && value >= 0 && value <= std::numeric_limits<int>::max(),
            "invalid box coordinate: " + value.dump());
    return value.get<int>();
}

constexpr float pointX = 0.65F, pointZ = 0.55F;

Room sceneRoom(const parabox::Room& grid, const std::string& name, Vec3 hsv) {
    return {grid.width, grid.height, name, roomDisplayName(name), hsv,
            {{-0.40F, 0.74F, 0.83F}, {1.0F, 0.94F, 0.87F}, 1.32F},
            {{grid.width * pointX, 3.0F, grid.height * pointZ}, {0.52F, 0.8F, 1.0F}, 0.42F}};
}

parabox::Room blankGrid(int width, int height, bool entrances) {
    parabox::Room grid;
    grid.width = width;
    grid.height = height;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (x && y && x + 1 < width && y + 1 < height) continue;
            if (entrances && (x == width / 2 || y == height / 2)) continue;
            grid.walls.insert({x, y});
        }
    }
    return grid;
}

Room workroom(const parabox::Room& grid, std::size_t index) {
    auto room = sceneRoom(grid, "workroom", {0.57F, 0.68F, 1.0F});
    if (index > 1) {
        room.name += std::to_string(index);
        room.displayName += " " + std::to_string(index);
    }
    return room;
}

constexpr std::array meshNames{"floor", "cube", "sphere", "cylinder", "cone", "prism", "frustum",
                               "door", "window", "wall", "custom_obj", "nurbs"};
constexpr std::array textureNames{"none", "stone", "tile", "wood_crate", "brushed_metal"};
static_assert(meshNames.size() == static_cast<std::size_t>(MeshKind::Nurbs) + 1);
static_assert(textureNames.size() == static_cast<std::size_t>(TextureKind::BrushedMetal) + 1);

template<typename Enum, std::size_t N>
Enum namedValue(const Json& value, const std::array<const char*, N>& names) {
    const auto& text = value.get_ref<const std::string&>();
    const auto it = std::find(names.begin(), names.end(), text);
    require(it != names.end(), "unknown kind: " + text);
    return static_cast<Enum>(it - names.begin());
}

float scalar(const Json& value) {
    require(value.is_number() && std::isfinite(value.get<float>()), "expected finite number");
    return value.get<float>();
}

Vec3 vector3(const Json& value) {
    require(value.is_array() && value.size() == 3, "expected vector[3]");
    return {scalar(value[0]), scalar(value[1]), scalar(value[2])};
}

Json components(Vec3 v) { return {v.x, v.y, v.z}; }

void validateSurface(const NurbsSurface& surface) {
    for (auto point : surface.controlPoints) {
        require(std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z), "invalid NURBS point");
    }
    for (float weight : surface.weights) {
        require(weight >= NurbsSurface::minWeight && weight <= NurbsSurface::maxWeight, "invalid NURBS weight");
    }
}

fs::path modelPath(const fs::path& file, const fs::path& reference) {
    const auto dir = reference.parent_path();
    require(reference.extension() == ".obj" && (dir.empty() || dir == "assets/models" || dir == "exports"),
            "invalid custom_mesh path");
    if (dir == "exports") return file.parent_path() / reference.filename();
    if (dir.empty() && fs::is_regular_file(file.parent_path() / reference)) return file.parent_path() / reference;
    return assetsDirectory(file) / "models" / reference.filename();
}

void readDecoration(const Json& decoration, const Indices& ids, std::vector<Room>& rooms, const fs::path& file) {
    using Array = Json::array_t;
    for (const auto& m : decoration.at("materials").get_ref<const Array&>()) identifier(m.at("id"));
    std::map<std::string, std::shared_ptr<const ObjMesh>> meshes;
    for (const auto& obj : decoration.at("objects").get_ref<const Array&>()) {
        identifier(obj.at("id"));
        Entity entity;
        entity.mesh = namedValue<MeshKind>(obj.at("kind"), meshNames);
        const auto& trs = obj.at("trs");
        auto& transform = entity.transform;
        transform.position = vector3(trs.at("translation"));
        transform.scale = vector3(trs.at("scale"));
        require(transform.scale.x > 0 && transform.scale.y > 0 && transform.scale.z > 0, "invalid object scale");
        const auto angles = vector3(trs.at("euler_xyz"));
        transform.pitch = angles.x;
        transform.yaw = angles.y;
        transform.roll = angles.z;
        const auto& m = obj.at("material");
        entity.material = {vector3(m.at("color")), scalar(m.at("shininess")), scalar(m.at("emission")),
                           namedValue<TextureKind>(m.at("texture"), textureNames)};
        require(entity.material.shininess >= 0 && entity.material.emission >= 0, "invalid material");
        entity.exhibit = obj.value("exhibit", false);
        if (entity.mesh == MeshKind::CustomObj) {
            entity.customMesh = obj.at("custom_mesh").get<std::string>();
            auto& mesh = meshes[entity.customMesh];
            if (!mesh) mesh = std::make_shared<ObjMesh>(ObjIO::loadObj(modelPath(file, entity.customMesh)));
            entity.geometry = mesh;
        } else if (entity.mesh == MeshKind::Nurbs) {
            const auto& points = obj.at("control_points").get_ref<const Array&>();
            const auto& weights = obj.at("weights").get_ref<const Array&>();
            auto surface = std::make_shared<NurbsSurface>();
            require(points.size() == surface->controlPoints.size() && weights.size() == surface->weights.size(),
                    "expected 16 NURBS control points and weights");
            for (std::size_t i = 0; i < points.size(); ++i) {
                surface->controlPoints[i] = vector3(points[i]);
                surface->weights[i] = scalar(weights[i]);
            }
            validateSurface(*surface);
            entity.nurbs = std::move(surface);
        }
        rooms.at(lookup(ids, obj.at("room"))).decorations.push_back(std::move(entity));
    }
    for (const auto& item : decoration.at("lights").get_ref<const Array&>()) {
        identifier(item.at("id"));
        auto& room = rooms.at(lookup(ids, item.at("room")));
        const auto kind = identifier(item.at("kind"));
        require(kind == "directional" || kind == "point", "unknown light: " + kind);
        auto& light = kind == "directional" ? room.directional : room.point;
        light = {vector3(item.at("vector")), vector3(item.at("color")), scalar(item.at("intensity"))};
        require(light.intensity >= 0 && (kind == "point" || dot(light.vector, light.vector) > 0), "invalid light");
    }
}

Level parseLevel(const Json& data, const fs::path& file, bool saved) {
    require(data.at("format_version") == "1.0", "unsupported format_version");
    const auto id = identifier(data.at("id"));
    const auto& grid = data.at("grid");
    require(grid.at("rules") == "push-enter-v1", "unsupported grid.rules");
    const auto& definitions = grid.at("rooms").get_ref<const Json::array_t&>();
    const auto& boxes = grid.at("boxes").get_ref<const Json::array_t&>();
    const auto& decoration = data.at("decoration");

    Indices roomIds, boxIds;
    std::vector<Room> rooms;
    std::vector<parabox::Room> grids;
    std::vector<parabox::Entity> entities(1);
    // 原关卡的普通箱按行编号。存档则显式记录实体序号和镜像，以保留出口引用与推箱顺序。
    const bool indexed = grid.contains("crates");
    std::map<std::pair<int, parabox::Vec>, char> markers;
    int players = 0;
    for (const auto& definition : definitions) {
        const auto name = identifier(definition.at("id"));
        const int index = static_cast<int>(rooms.size());
        require(roomIds.emplace(name, index).second, "duplicate room: " + name);
        const auto& hsv = definition.at("hsv");
        require(hsv.is_array() && hsv.size() == 3, name + ": expected hsv[3]");
        for (const auto& value : hsv) {
            require(value.is_number() && value >= 0 && value <= 1, name + ": hsv outside [0,1]");
        }

        const auto rows = definition.at("rows").get<std::vector<std::string>>();
        require(!rows.empty() && !rows.front().empty(), name + ": empty room");
        parabox::Room room;
        room.width = static_cast<int>(rows.front().size());
        room.height = static_cast<int>(rows.size());
        for (int y = 0; y < room.height; ++y) {
            require(rows[y].size() == rows.front().size(), name + ": unequal row lengths");
            for (int x = 0; x < room.width; ++x) {
                const parabox::Vec cell{x, y};
                switch (rows[y][x]) {
                    case '#': room.walls.insert(cell); break;
                    case '.': break;
                    case 'g': room.boxGoals.insert(cell); break;
                    case 'p': room.playerGoals.insert(cell); break;
                    case '@':
                        ++players;
                        entities[0].spot = {index, cell};
                        break;
                    case 'o':
                        if (indexed) markers[{index, cell}] = 'o';
                        else entities.push_back({{index, cell}});
                        break;
                    case 'B': markers[{index, cell}] = 'B'; break;
                    default: throw std::runtime_error(name + ": invalid tile " + rows[y][x]);
                }
            }
        }
        const auto extraGoals = [&](const char* key, std::set<parabox::Vec>& goals) {
            if (!definition.contains(key)) return;
            for (const auto& at : definition.at(key).get_ref<const Json::array_t&>()) {
                const parabox::Vec cell{coordinate(at.at("x")), coordinate(at.at("y"))};
                require(room.contains(cell) && !room.walls.count(cell), "invalid extra goal");
                goals.insert(cell);
            }
        };
        extraGoals("extra_box_goals", room.boxGoals);
        extraGoals("extra_player_goals", room.playerGoals);
        rooms.push_back(sceneRoom(room, name, vector3(hsv)));
        rooms.back().displayName = definition.value("display_name", rooms.back().displayName);
        grids.push_back(std::move(room));
    }

    // 先收齐房间和箱实例，再解引用，允许前向引用和自引用。
    const int root = lookup(roomIds, grid.at("root_room"));
    require(players == 1 && entities[0].spot.room == root, "expected one player in root_room");
    entities[0].spot.flip = grid.value("player_flip_h", false);
    const auto addBox = [&](const Json& box, bool nested) {
        const auto name = identifier(box.at("id"));
        const int parent = lookup(roomIds, box.at("room"));
        const auto& at = box.at("at");
        const parabox::Vec cell{coordinate(at.at("x")), coordinate(at.at("y"))};
        const auto marker = markers.find({parent, cell});
        require(marker != markers.end() && marker->second == (nested ? 'B' : 'o'), name + ": no matching box");
        markers.erase(marker);
        const auto slot = indexed ? coordinate(box.at("index")) : static_cast<int>(entities.size());
        require(boxIds.emplace(name, slot).second, "duplicate box: " + name);
        const parabox::Entity entity{{parent, cell, box.at("flip_h").get<bool>()},
                                     nested ? lookup(roomIds, box.at("interior_room")) : -1,
                                     box.at("movable").get<bool>()};
        if (indexed) {
            require(slot > 0 && static_cast<std::size_t>(slot) < entities.size() && entities[slot].spot.room == -1,
                    "invalid or duplicate box index");
            entities[slot] = entity;
        } else {
            entities.push_back(entity);
        }
    };
    if (indexed) {
        entities.resize(1 + markers.size(), parabox::Entity{{-1, {}}});
        for (const auto& crate : grid.at("crates").get_ref<const Json::array_t&>()) addBox(crate, false);
    }
    for (const auto& box : boxes) addBox(box, true);
    require(markers.empty(), "missing box definition");
    for (int i = 0; i < static_cast<int>(grids.size()); ++i) {
        const auto& exit = definitions[i].at("exit_box");
        // 自引用或环形关卡的初始房间也有出口箱。
        if (exit.is_null()) {
            require(saved || i == root, rooms[i].name + ": missing exit_box");
            continue;
        }
        const int box = lookup(boxIds, exit);
        require(entities[box].inside == i, rooms[i].name + ": exit_box points to a different room");
        grids[i].exitBox = box;
    }
    readDecoration(decoration, roomIds, rooms, file);
    return {id, data.at("title").get<std::string>(), std::move(rooms),
            {std::move(grids), std::move(entities)}, decoration};
}

void removeEntityAndPrune(std::vector<parabox::Room>& grids, std::vector<parabox::Entity>& entities,
                          std::vector<parabox::Entity>::iterator found) {
    const auto removed = found - entities.begin();
    entities.erase(found);
    // 删除会压紧实体编号。共享房间优先保留原出口，删掉出口时改用仍存在的入口。
    for (int i = 0; i < static_cast<int>(grids.size()); ++i) {
        auto& exit = grids[i].exitBox;
        if (exit > removed) --exit;
        else if (exit == removed) {
            const auto next = std::find_if(entities.begin(), entities.end(),
                                           [i](const parabox::Entity& e) { return e.inside == i; });
            exit = next == entities.end() ? -1 : static_cast<int>(next - entities.begin());
        }
    }
    // 清理失去入口且与玩家当前房间不连通的孤立子房目标，避免残留目标阻塞通关。
    std::vector<bool> reachable(grids.size(), false);
    int root = entities.front().spot.room;
    while (grids[root].exitBox >= 0 && !reachable[root]) {
        reachable[root] = true;
        root = entities[grids[root].exitBox].spot.room;
    }
    std::fill(reachable.begin(), reachable.end(), false);
    std::vector<int> stack{root};
    reachable[root] = true;
    while (!stack.empty()) {
        const int current = stack.back();
        stack.pop_back();
        for (const auto& entity : entities) {
            if (entity.spot.room == current && entity.inside >= 0 && !reachable[entity.inside]) {
                reachable[entity.inside] = true;
                stack.push_back(entity.inside);
            }
        }
    }
    for (int i = 0; i < static_cast<int>(grids.size()); ++i) {
        if (!reachable[i]) {
            grids[i].boxGoals.clear();
            grids[i].playerGoals.clear();
        }
    }
}

}

Level makeBlankLevel() {
    const auto yard = blankGrid(9, 7, false);
    const auto child = blankGrid(5, 5, true);
    return {"custom", "自建关卡", {sceneRoom(yard, "yard", {0.58F, 0.06F, 0.94F}), workroom(child, 1)},
            {{yard, child}, {{{0, {4, 3}}}}},
            {{"objects", Json::array()}, {"materials", Json::array()}, {"lights", Json::array()}}};
}

bool Level::paint(parabox::Vec cell, Brush brush) {
    const int parent = solver.spot(parabox::PushSolver::playerId).room;
    if (brush == Brush::Size || !solver.room(parent).contains(cell)) return false;
    auto grids = solver.rooms();
    auto entities = solver.entities();
    auto& grid = grids[parent];
    const auto found = std::find_if(entities.begin(), entities.end(), [&](const parabox::Entity& entity) {
        return entity.spot.room == parent && entity.spot.cell == cell;
    });
    const bool player = found == entities.begin();
    const bool box = found != entities.end() && !player;
    const bool nested = box && found->inside >= 0;
    if (player && (brush == Brush::Wall || brush == Brush::Crate || brush == Brush::Portal)) return false;

    const bool goal = brush == Brush::BoxGoal || brush == Brush::PlayerGoal;
    if (box && !goal) removeEntityAndPrune(grids, entities, found);
    if (brush == Brush::Wall || brush == Brush::Floor) {
        grid.boxGoals.erase(cell);
        grid.playerGoals.erase(cell);
    }
    if (brush == Brush::Wall) grid.walls.insert(cell);
    else grid.walls.erase(cell);
    if (goal) {
        auto& target = brush == Brush::BoxGoal ? grid.boxGoals : grid.playerGoals;
        auto& other = brush == Brush::BoxGoal ? grid.playerGoals : grid.boxGoals;
        other.erase(cell);
        if (!target.erase(cell)) target.insert(cell);
    } else if (brush == Brush::Player) {
        entities.front().spot.cell = cell;
    } else if (brush == Brush::Crate && !box) {
        entities.push_back({{parent, cell}});
    } else if (brush == Brush::Portal && !nested) {
        int child = 1;
        while (child < static_cast<int>(grids.size()) && (child == parent || grids[child].exitBox >= 0)) ++child;
        if (child == static_cast<int>(grids.size())) {
            grids.push_back(blankGrid(5, 5, true));
            rooms.push_back(workroom(grids.back(), child));
        }
        grids[child].exitBox = static_cast<int>(entities.size());
        entities.push_back({{parent, cell}, child});
    }
    // 以当前局面重新开局，旧回合中的实体编号随之失效。
    solver = {std::move(grids), std::move(entities)};
    return true;
}

bool Level::resizeRoom(int deltaWidth, int deltaHeight) {
    const int parent = solver.spot(parabox::PushSolver::playerId).room;
    const auto& old = solver.room(parent);
    const int width = old.width + std::clamp(deltaWidth, 3 - old.width, 13 - old.width);
    const int height = old.height + std::clamp(deltaHeight, 3 - old.height, 11 - old.height);
    if (width == old.width && height == old.height) return false;

    auto grids = solver.rooms();
    auto entities = solver.entities();
    auto& grid = grids[parent];
    grid.width = width;
    grid.height = height;
    // 从原网格一次映射两条活动边，右下角同时随宽、高移动。
    grid.walls.clear();
    for (auto cell : old.walls) {
        if (cell.x == old.width - 1) cell.x = width - 1;
        if (cell.y == old.height - 1) cell.y = height - 1;
        if (grid.contains(cell)) grid.walls.insert(cell);
    }
    for (int y : {0, height - 1}) {
        if (!grid.walls.count({old.width - 2, y})) continue;
        for (int x = old.width - 1; x < width - 1; ++x) grid.walls.insert({x, y});
    }
    for (int x : {0, width - 1}) {
        if (!grid.walls.count({x, old.height - 2})) continue;
        for (int y = old.height - 1; y < height - 1; ++y) grid.walls.insert({x, y});
    }

    // 移入的墙要让出目标、实体和玩家钳制后的落点。
    for (auto* goals : {&grid.boxGoals, &grid.playerGoals}) {
        for (auto it = goals->begin(); it != goals->end();) {
            if (grid.contains(*it)) {
                grid.walls.erase(*it);
                ++it;
            } else {
                it = goals->erase(it);
            }
        }
    }
    auto& player = entities.front().spot.cell;
    player.x = std::clamp(player.x, 0, width - 1);
    player.y = std::clamp(player.y, 0, height - 1);
    grid.walls.erase(player);
    for (int i = static_cast<int>(entities.size()) - 1; i > 0; --i) {
        const auto spot = entities[i].spot;
        if (spot.room != parent) continue;
        if (!grid.contains(spot.cell) || spot.cell == player) {
            removeEntityAndPrune(grids, entities, entities.begin() + i);
        } else {
            grid.walls.erase(spot.cell);
        }
    }
    solver = {std::move(grids), std::move(entities)};
    syncRoomSizes();
    return true;
}

void Level::syncRoomSizes() {
    // 默认位置跟随尺寸，手调坐标仅在缩图后超出两格时按比例收回。
    const auto adjust = [](float& position, int before, int after, float ratio) {
        if (position == before * ratio) position = after * ratio;
        else if (after < before && (position < -2 || position > after + 1)) {
            position *= static_cast<float>(after) / before;
        }
    };
    for (std::size_t i = 0; i < rooms.size(); ++i) {
        auto& room = rooms[i];
        const auto& grid = solver.room(i);
        adjust(room.point.vector.x, room.width, grid.width, pointX);
        adjust(room.point.vector.z, room.height, grid.height, pointZ);
        room.width = grid.width;
        room.height = grid.height;
    }
}

std::filesystem::path assetsDirectory(const std::filesystem::path& executable) {
    namespace fs = std::filesystem;
    const auto bin = fs::absolute(executable).lexically_normal().parent_path();
    const auto cwd = fs::current_path();
    std::vector<fs::path> bases{bin, bin.parent_path(), cwd, cwd / "ParaBrick3D"};
#ifdef PARABRICK_SOURCE_DIR
    bases.emplace_back(PARABRICK_SOURCE_DIR);
#endif
    for (const auto& base : bases) {
        const auto path = base / "assets";
        if (fs::is_directory(path / "levels")) return path;
    }
    throw std::runtime_error("cannot locate assets/levels from " + bin.string() + " or " + cwd.string());
}

void saveLevelJson(const Level& level, const fs::path& file) {
    const auto& solver = level.solver;
    const auto& entities = solver.entities();
    const auto& player = solver.spot(parabox::PushSolver::playerId);
    const auto boxId = [](int i) { return "box-" + std::to_string(i); };
    const auto point = [](parabox::Vec cell) { return Json{{"x", cell.x}, {"y", cell.y}}; };
    Json grid{{"rules", "push-enter-v1"}, {"root_room", level.rooms.at(player.room).name},
              {"player_flip_h", player.flip}, {"rooms", Json::array()},
              {"boxes", Json::array()}, {"crates", Json::array()}};
    Json decoration{{"objects", Json::array()}, {"materials", Json::array()}, {"lights", Json::array()}};
    for (int i = 0; i < static_cast<int>(level.rooms.size()); ++i) {
        const auto& room = level.rooms[i];
        const auto& board = solver.room(i);
        Json definition{{"id", room.name}, {"display_name", room.displayName}, {"hsv", components(room.hsv)},
                        {"exit_box", board.exitBox < 0 ? Json(nullptr) : Json(boxId(board.exitBox))}};
        std::vector<std::string> rows(board.height, std::string(board.width, '.'));
        for (const auto cell : board.walls) rows.at(cell.y).at(cell.x) = '#';
        for (int j = 0; j < static_cast<int>(entities.size()); ++j) {
            const auto& entity = entities[j];
            const auto spot = entity.spot;
            if (spot.room != i) continue;
            auto& tile = rows.at(spot.cell.y).at(spot.cell.x);
            if (j == parabox::PushSolver::playerId) {
                tile = '@';
                continue;
            }
            const bool nested = entity.inside >= 0;
            tile = nested ? 'B' : 'o';
            Json box{{"id", boxId(j)}, {"index", j}, {"room", room.name}, {"at", point(spot.cell)},
                     {"flip_h", spot.flip}, {"movable", entity.movable}};
            if (nested) box["interior_room"] = level.rooms.at(entity.inside).name;
            grid[nested ? "boxes" : "crates"].push_back(std::move(box));
        }
        const auto goals = [&](const std::set<parabox::Vec>& cells, char marker, const char* key) {
            for (const auto cell : cells) {
                auto& tile = rows.at(cell.y).at(cell.x);
                if (tile == '.') tile = marker;
                else definition[key].push_back(point(cell));
            }
        };
        goals(board.boxGoals, 'g', "extra_box_goals");
        goals(board.playerGoals, 'p', "extra_player_goals");
        definition["rows"] = std::move(rows);
        grid["rooms"].push_back(std::move(definition));

        auto& objects = decoration["objects"];
        for (const auto& entity : room.decorations) {
            const auto& t = entity.transform;
            const auto& m = entity.material;
            Json trs{{"translation", components(t.position)}, {"euler_xyz", {t.pitch, t.yaw, t.roll}},
                     {"scale", components(t.scale)}};
            Json material{{"color", components(m.color)}, {"shininess", m.shininess}, {"emission", m.emission},
                          {"texture", textureNames.at(static_cast<std::size_t>(m.texture))}};
            objects.push_back({{"id", "object-" + std::to_string(objects.size())}, {"room", room.name},
                               {"kind", meshNames.at(static_cast<std::size_t>(entity.mesh))},
                               {"trs", std::move(trs)}, {"material", std::move(material)},
                               {"custom_mesh", entity.customMesh}, {"exhibit", entity.exhibit}});
            if (entity.mesh == MeshKind::Nurbs) {
                require(entity.nurbs != nullptr, "missing NURBS surface");
                validateSurface(*entity.nurbs);
                auto& obj = objects.back();
                for (auto point : entity.nurbs->controlPoints) obj["control_points"].push_back(components(point));
                obj["weights"] = entity.nurbs->weights;
            }
        }
        const auto light = [&](const char* kind, const Light& source) {
            decoration["lights"].push_back({{"id", room.name + "-" + kind}, {"room", room.name},
                                            {"kind", kind}, {"vector", components(source.vector)},
                                            {"color", components(source.color)}, {"intensity", source.intensity}});
        };
        light("directional", room.directional);
        light("point", room.point);
    }
    const Json data{{"format_version", "1.0"}, {"status", "prototype_verified"}, {"id", level.id},
                    {"title", level.title}, {"grid", std::move(grid)}, {"decoration", std::move(decoration)}};
    if (!file.parent_path().empty()) fs::create_directories(file.parent_path());
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path temporary = file.string() + "." + std::to_string(stamp) + ".tmp";
    try {
        std::ofstream output(temporary);
        output.exceptions(std::ios::failbit | std::ios::badbit);
        output << data.dump(2) << '\n';
        output.close();
        fs::rename(temporary, file);
    } catch (...) {
        fs::remove(temporary);
        throw;
    }
}

static Level readLevelFile(const fs::path& file, bool saved) {
    try {
        std::ifstream input(file);
        require(input.is_open(), "cannot open level");
        auto level = parseLevel(Json::parse(input), file, saved);
        require(saved || level.id == file.stem().string(), "level id does not match filename");
        return level;
    } catch (const std::exception& error) {
        throw std::runtime_error(file.string() + ": " + error.what());
    }
}

Level loadLevel(const fs::path& file) { return readLevelFile(file, false); }

Level loadSavedLevel(const fs::path& file) { return readLevelFile(file, true); }

}
