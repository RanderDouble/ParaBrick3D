#include "gameplay/LevelLoader.hpp"

#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>

namespace parabrick {
namespace {

using Json = nlohmann::json;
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

Room sceneRoom(const parabox::Room& grid, const std::string& name, Vec3 hsv) {
    return {grid.width, grid.height, name, roomDisplayName(name), hsv,
            {{-0.48F, 0.95F, 0.38F}, {1.0F, 0.94F, 0.87F}, 0.8F},
            {{grid.width * 0.65F, 3.0F, grid.height * 0.55F}, {0.52F, 0.8F, 1.0F}, 1.1F}};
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

Level parseLevel(const Json& data) {
    require(data.at("format_version") == "1.0", "unsupported format_version");
    const auto id = identifier(data.at("id"));
    const auto& grid = data.at("grid");
    require(grid.at("rules") == "push-enter-v1", "unsupported grid.rules");
    const auto& definitions = grid.at("rooms").get_ref<const Json::array_t&>();
    const auto& boxes = grid.at("boxes").get_ref<const Json::array_t&>();
    const auto& decoration = data.at("decoration");
    for (const char* key : {"objects", "materials", "lights"}) {
        const auto& items = decoration.at(key).get_ref<const Json::array_t&>();
        for (const auto& item : items) {
            identifier(item.at("id"));
            if (std::string_view(key) == "materials") continue;
            identifier(item.at("kind"));
            const auto& trs = item.at("trs");
            for (const char* field : {"translation", "rotation_xyzw", "scale"}) {
                const auto& values = trs.at(field);
                const std::size_t count = std::string_view(field) == "rotation_xyzw" ? 4 : 3;
                require(values.is_array() && values.size() == count
                        && std::all_of(values.begin(), values.end(), [](const Json& v) { return v.is_number(); }),
                        std::string("invalid decoration TRS: ") + field);
            }
        }
    }

    Indices roomIds, boxIds;
    std::vector<Room> rooms;
    std::vector<parabox::Room> grids;
    std::vector<parabox::Entity> entities(1);
    std::set<std::pair<int, parabox::Vec>> markers;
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
                    case 'o': entities.push_back({{index, cell}}); break;
                    case 'B': markers.emplace(index, cell); break;
                    default: throw std::runtime_error(name + ": invalid tile " + rows[y][x]);
                }
            }
        }
        rooms.push_back(sceneRoom(room, name, {hsv[0].get<float>(), hsv[1].get<float>(), hsv[2].get<float>()}));
        grids.push_back(std::move(room));
    }

    // 先收齐房间和箱实例，再解引用，允许前向引用和自引用。
    const int root = lookup(roomIds, grid.at("root_room"));
    require(players == 1 && entities[0].spot.room == root, "expected one player in root_room");
    for (const auto& box : boxes) {
        const auto name = identifier(box.at("id"));
        require(boxIds.emplace(name, entities.size()).second, "duplicate box: " + name);
        const int parent = lookup(roomIds, box.at("room"));
        const auto& at = box.at("at");
        const parabox::Vec cell{coordinate(at.at("x")), coordinate(at.at("y"))};
        require(markers.erase({parent, cell}) == 1, name + ": no matching B at box position");
        entities.push_back({{parent, cell, box.at("flip_h").get<bool>()},
                            lookup(roomIds, box.at("interior_room")), box.at("movable").get<bool>()});
    }
    require(markers.empty(), "missing box definition for B");
    for (int i = 0; i < static_cast<int>(grids.size()); ++i) {
        const auto& exit = definitions[i].at("exit_box");
        // 自引用或环形关卡的初始房间也有出口箱。
        if (exit.is_null()) {
            require(i == root, rooms[i].name + ": missing exit_box");
            continue;
        }
        const int box = lookup(boxIds, exit);
        require(entities[box].inside == i, rooms[i].name + ": exit_box points to a different room");
        grids[i].exitBox = box;
    }
    return {id, data.at("title").get<std::string>(), std::move(rooms),
            {std::move(grids), std::move(entities)}, decoration};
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
    if (!solver.room(parent).contains(cell)) return false;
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
    if (box && !goal) {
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
        int root = parent;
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

Level loadLevel(const std::filesystem::path& file) {
    try {
        std::ifstream input(file);
        require(input.is_open(), "cannot open level");
        auto level = parseLevel(Json::parse(input));
        require(level.id == file.stem().string(), "level id does not match filename");
        return level;
    } catch (const std::exception& error) {
        throw std::runtime_error(file.string() + ": " + error.what());
    }
}

}
