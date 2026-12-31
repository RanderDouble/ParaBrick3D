#include "scene/ObjIO.hpp"

#include <charconv>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <stdexcept>

namespace parabrick {
namespace fs = std::filesystem;
namespace ObjIO {
namespace {

using Materials = std::map<std::string, Material>;

Vec3 readVector(std::istream& line) {
    Vec3 v;
    if (!(line >> v.x >> v.y >> v.z) || !std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) {
        throw std::runtime_error("expected three finite coordinates");
    }
    return v;
}

void readMaterials(const fs::path& file, Materials& materials) {
    if (!fs::exists(file)) return;
    std::ifstream input(file);
    if (!input) throw std::runtime_error("cannot open " + file.string());
    Material* current = nullptr;
    std::string line, key, name;
    while (std::getline(input, line)) {
        std::istringstream row(line.substr(0, line.find('#')));
        if (!(row >> key)) continue;
        if (key == "newmtl") {
            if (!(row >> name)) throw std::runtime_error("missing material name");
            current = &materials[name];
        } else if (current && key == "Kd") {
            current->color = readVector(row);
        } else if (current && key == "Ns") {
            if (!(row >> current->shininess) || current->shininess < 0 || !std::isfinite(current->shininess)) {
                throw std::runtime_error("invalid Ns in " + file.string());
            }
        }
    }
    if (input.bad()) throw std::runtime_error("cannot read " + file.string());
}

int indexValue(std::string_view token) {
    int index = 0;
    const auto end = token.data() + token.size();
    const auto result = std::from_chars(token.data(), end, index);
    if (result.ec != std::errc{} || result.ptr != end || !index) {
        throw std::runtime_error("invalid face index: " + std::string(token));
    }
    return index;
}

Vec3 lookup(const std::vector<Vec3>& values, std::string_view token) {
    const auto n = indexValue(token);
    const auto index = n < 0 ? static_cast<std::int64_t>(values.size()) + n : n - 1;
    if (index < 0 || static_cast<std::size_t>(index) >= values.size()) {
        throw std::runtime_error("face index out of range: " + std::string(token));
    }
    return values[index];
}

Vertex faceVertex(std::string_view token, const std::vector<Vec3>& positions, const std::vector<Vec3>& normals) {
    const auto slash = token.find('/');
    Vertex result{lookup(positions, token.substr(0, slash)), {}};
    if (slash == token.npos) return result;
    token.remove_prefix(slash + 1);
    const auto second = token.find('/');
    // 工坊纹理使用局部坐标投影，只校验 vt 索引的格式。
    if (second != 0) indexValue(token.substr(0, second));
    if (second != token.npos) result.normal = lookup(normals, token.substr(second + 1));
    return result;
}

void normalizeMesh(ObjMesh& mesh) {
    if (mesh.vertices.empty()) throw std::runtime_error("no valid triangles");
    auto low = mesh.vertices.front().position, high = low;
    for (const auto& v : mesh.vertices) {
        const auto p = v.position;
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    }
    const auto span = high - low;
    const float longest = std::max({span.x, span.y, span.z});
    if (!std::isfinite(longest) || longest <= 0) throw std::runtime_error("invalid bounds");
    for (auto& vertex : mesh.vertices) {
        const auto offset = vertex.position - low;
        vertex.position = {(offset.x - span.x * 0.5F) / longest, (offset.y - span.y * 0.5F) / longest,
                           (offset.z - span.z * 0.5F) / longest};
    }
}

}

ObjMesh loadObj(const fs::path& file) {
    std::ifstream input(file);
    if (!input) throw std::runtime_error("cannot open OBJ: " + file.string());
    ObjMesh mesh;
    std::vector<Vec3> positions, normals;
    Materials materials;
    std::string line, key, name, token;
    std::size_t lineNumber = 0;
    bool newPart = true;
    try {
        while (std::getline(input, line)) {
            ++lineNumber;
            std::istringstream row(line.substr(0, line.find('#')));
            if (!(row >> key)) continue;
            if (key == "v") {
                positions.push_back(readVector(row));
            } else if (key == "vn") {
                const auto n = readVector(row);
                const float length = std::hypot(n.x, n.y, n.z);
                if (!std::isfinite(length) || !length) throw std::runtime_error("invalid normal");
                normals.push_back({n.x / length, n.y / length, n.z / length});
            } else if (key == "mtllib") {
                std::string library;
                std::getline(row >> std::ws, library);
                library.erase(library.find_last_not_of(" \t\r") + 1);
                const fs::path path(library);
                if (path.empty() || path.is_absolute() || *path.lexically_normal().begin() == "..") {
                    throw std::runtime_error("invalid mtllib path");
                }
                readMaterials(file.parent_path() / path, materials);
            } else if (key == "usemtl") {
                if (!(row >> name)) throw std::runtime_error("missing usemtl name");
                newPart = true;
            } else if (key == "f") {
                std::vector<Vertex> face;
                while (row >> token) face.push_back(faceVertex(token, positions, normals));
                if (face.size() < 3) throw std::runtime_error("face has fewer than three corners");
                for (std::size_t i = 2; i < face.size(); ++i) {
                    const auto a = face[0], b = face[i - 1], c = face[i];
                    const auto ab = b.position - a.position;
                    const auto ac = c.position - a.position;
                    const float scale = std::max({std::abs(ab.x), std::abs(ab.y), std::abs(ab.z),
                                                  std::abs(ac.x), std::abs(ac.y), std::abs(ac.z)});
                    if (!scale) continue;
                    const auto n = cross({ab.x / scale, ab.y / scale, ab.z / scale},
                                         {ac.x / scale, ac.y / scale, ac.z / scale});
                    const float length = std::hypot(n.x, n.y, n.z);
                    if (!length) continue;
                    if (!std::isfinite(length)) throw std::runtime_error("invalid face coordinates");
                    if (newPart) {
                        mesh.parts.push_back({mesh.vertices.size(), 0, materials[name]});
                        newPart = false;
                    }
                    for (auto v : {a, b, c}) {
                        if (dot(v.normal, v.normal) == 0) v.normal = {n.x / length, n.y / length, n.z / length};
                        mesh.vertices.push_back(v);
                    }
                    mesh.parts.back().count += 3;
                }
            }
        }
        if (input.bad()) throw std::runtime_error("read failed");
        normalizeMesh(mesh);
        return mesh;
    } catch (const std::exception& e) {
        throw std::runtime_error(file.string() + ":" + std::to_string(lineNumber) + ": " + e.what());
    }
}

namespace {

std::ostream& operator<<(std::ostream& out, Vec3 v) {
    return out << v.x << ' ' << v.y << ' ' << v.z;
}

class RoomWriter : private RoomGeometry {
public:
    RoomWriter(std::ostream& obj, std::ostream& mtl) : obj_(obj), mtl_(mtl) {}

    void write(const Level& level, int index) const {
        const auto& room = level.rooms.at(index);
        const float win = level.solver.isWin() ? 1 : 0;
        drawBoard(level, index, roomColors(room.hsv, 1, win), win, BoardPass::Main, nullptr);
        const auto& entities = level.solver.entities();
        for (int i = 0; i < static_cast<int>(entities.size()); ++i) {
            const auto& entity = entities[i];
            if (entity.spot.room != index) continue;
            const auto model = Mat4::translate(position(entity.spot.cell));
            if (i == parabox::PushSolver::playerId) {
                drawPlayer(model * Mat4::translate({0, 0.5F, 0}));
            } else if (entity.inside < 0) {
                drawCrate(model);
            } else {
                const auto ratio = 0.96F / std::max(room.width, room.height);
                const auto colors = roomColors(level.rooms.at(entity.inside).hsv, ratio, win);
                drawPortalBody(model, colors, &level.solver.room(entity.inside), entity.spot.flip);
                drawPortalTop(model, colors);
            }
        }
        drawDecorations(level, index);
    }

private:
    std::ostream& obj_;
    std::ostream& mtl_;
    mutable std::map<std::array<float, 5>, std::size_t> materials_;
    mutable std::size_t offset_{};

    void drawMesh(const Entity& entity, const Mat4& model, Surface, std::size_t first,
                  std::size_t count) const override {
        const auto& m = entity.material;
        const auto color = m.color;
        const std::array params{color.x, color.y, color.z, m.shininess, m.emission};
        const auto [it, added] = materials_.emplace(params, materials_.size() + 1);
        if (added) {
            mtl_ << "newmtl m" << it->second << "\nKa " << color * 0.24F << "\nKd " << color
                 << "\nKs 0.1 0.1 0.1\nNs " << m.shininess << "\nKe " << color * m.emission << "\nd 1.0\n\n";
        }
        obj_ << "usemtl m" << it->second << '\n';
        std::vector<Vertex> primitive;
        if (entity.mesh == MeshKind::Nurbs) primitive = tessellateNurbs(*entity.nurbs);
        else if (entity.mesh != MeshKind::CustomObj) primitive = primitiveVertices(entity.mesh);
        const auto& vertices = entity.mesh == MeshKind::CustomObj ? entity.geometry->vertices : primitive;
        if (!count) count = vertices.size();
        const auto normal = model.normalMatrix();
        for (std::size_t i = first; i < first + count; ++i) {
            const auto& v = vertices.at(i);
            const auto n = v.normal;
            const auto direction = [&](int row) {
                return normal[row] * n.x + normal[row + 3] * n.y + normal[row + 6] * n.z;
            };
            obj_ << "v " << model.transformPoint(v.position)
                 << "\nvn " << normalized({direction(0), direction(1), direction(2)}) << '\n';
        }
        for (std::size_t i = 0; i < count; i += 3) {
            obj_ << 'f';
            for (int j = 0; j < 3; ++j) {
                ++offset_;
                obj_ << ' ' << offset_ << "//" << offset_;
            }
            obj_ << '\n';
        }
    }
};

}

void exportRoomObj(const Level& level, int roomIndex, const fs::path& objPath) {
    if (!objPath.parent_path().empty()) fs::create_directories(objPath.parent_path());
    auto mtlPath = objPath;
    mtlPath.replace_extension(".mtl");
    if (fs::exists(objPath) || fs::exists(mtlPath)) throw std::runtime_error("model already exists");
    try {
        std::ofstream obj(objPath), mtl(mtlPath);
        obj.exceptions(std::ios::failbit | std::ios::badbit);
        mtl.exceptions(std::ios::failbit | std::ios::badbit);
        obj << std::setprecision(9) << "mtllib " << mtlPath.filename().string() << '\n';
        mtl << std::setprecision(9);
        RoomWriter(obj, mtl).write(level, roomIndex);
        mtl.close();
        obj.close();
    } catch (...) {
        fs::remove(objPath);
        fs::remove(mtlPath);
        throw;
    }
}

}

void RoomGeometry::draw(const Entity& entity, const Mat4& parent, Surface surface) const {
    const Mat4 model = parent * entity.transform.matrix();
    if (entity.mesh == MeshKind::Door) return drawDoor(model, entity.material);
    if (entity.mesh == MeshKind::Window) return drawWindow(model, entity.material);
    if (entity.mesh == MeshKind::Wall) return draw({{}, entity.material}, model);
    if (entity.mesh == MeshKind::Nurbs && !entity.nurbs) throw std::runtime_error("missing NURBS surface");
    if (entity.mesh != MeshKind::CustomObj) return drawMesh(entity, model, surface, 0, 0);
    if (!entity.geometry || entity.geometry->parts.empty()) throw std::runtime_error("missing mesh: " + entity.customMesh);

    // 工坊只覆盖用户调过的色泽，保留其余分组的 MTL 参数。
    const auto& original = entity.geometry->parts.front().material;
    Entity piece = entity;
    const auto delta = entity.material.color - original.color;
    for (const auto& part : entity.geometry->parts) {
        if (dot(delta, delta) == 0) piece.material.color = part.material.color;
        if (entity.material.shininess == original.shininess) piece.material.shininess = part.material.shininess;
        drawMesh(piece, model, surface, part.first, part.count);
    }
}

void RoomGeometry::drawDoor(const Mat4& model, Material material) const {
    const Material trim{material.color * 0.44F, material.shininess, material.emission, material.texture};
    draw({{{0, -0.46F, 0}, {1, 0.08F, 0.74F}}, material}, model);
    for (float x : {-0.41F, 0.41F}) {
        draw({{{x, -0.39F, 0}, {0.18F, 0.22F, 1}}, trim, MeshKind::Frustum}, model);
        draw({{{x, 0.05F, 0}, {0.10F, 0.66F, 0.58F}}, material, MeshKind::Cylinder}, model);
    }
    draw({{{0, 0.43F, 0}, {1, 0.10F, 0.88F}}, trim}, model);
    draw({{{0, 0.49F, 0}, {0.72F, 0.02F, 0.77F}}, material}, model);
}

void RoomGeometry::drawWindow(const Mat4& model, Material material) const {
    const Material pane{material.color * 0.30F + Vec3{0.04F, 0.26F, 0.36F},
                        material.shininess, material.emission + 0.52F, material.texture};
    draw({{{}, {0.86F, 0.82F, 0.28F}}, pane}, model);
    for (float side : {-1.0F, 1.0F}) {
        draw({{{0, side * 0.455F, 0}, {1, 0.09F, 1}}, material}, model);
        draw({{{side * 0.46F, 0, 0}, {0.08F, 0.82F, 1}}, material}, model);
    }
    draw({{{}, {0.055F, 0.82F, 0.74F}}, material}, model);
}

void RoomGeometry::drawLamp(Vec3 center, const Room& room, Material trim) const {
    const auto model = Mat4::translate(center);
    draw({{{0, 2.36F, 0.68F}, {0.105F, 0.40F, 0.105F}, 0, 1.570796327F},
          trim, MeshKind::Cylinder}, model);
    const auto light = room.directional.color;
    const Material glow{{light.x, light.y * 0.63F, light.z * 0.23F}, 48, 0.80F};
    draw({{{0, 2.12F, 0.88F}, {0.44F, 0.44F, 0.44F}}, glow, MeshKind::Sphere}, model);
    draw({{{0, 2.45F, 0.88F}, {0.43F, 0.29F, 0.43F}}, trim, MeshKind::Cone}, model);
}

std::vector<Entity> RoomGeometry::drawBoard(const Level& level, int index, RoomColors colors, float win,
                                            BoardPass pass, const WallProjection* projection,
                                            std::vector<Opening>* openings) const {
    const bool miniature = pass == BoardPass::Miniature;
    const bool shadow = pass == BoardPass::Shadow;
    const auto& room = level.rooms.at(index);
    const auto& grid = level.solver.room(index);
    const auto [floor, wall] = colors;
    const Vec3 base = floor * 0.36F;
    const float w = static_cast<float>(room.width);
    const float h = static_cast<float>(room.height);
    const float cx = (w - 1) * 0.5F;
    const float cz = (h - 1) * 0.5F;
    constexpr float cutHeight = 0.06F;
    std::vector<Entity> ghosts;
    const Material stone{wall, 40, 0, TextureKind::Stone};
    const Material footing{wall * 0.44F, 40, 0, TextureKind::Stone};
    const Material trim{wall * 0.20F + Vec3{0.045F, 0.038F, 0.035F}, 58, 0.05F, TextureKind::BrushedMetal};
    const int lampSpacing = room.width >= 7 ? 4 : 3;
    int lastLamp = -lampSpacing;
    if (pass == BoardPass::Main) {
        draw({{{cx, -0.21F, cz}, {w + 0.06F, 0.41F, h + 0.06F}}, {base, 18}});
        draw({{{cx, -0.30F, cz}, {w + 0.075F, 0.046F, h + 0.075F}}, {wall, 24, 0.3F}});
    }

    for (int row = 0; row < room.height; ++row) {
        for (int column = 0; column < room.width; ++column) {
            const parabox::Vec cell{column, row};
            const auto center = position(cell);
            const float x = center.x, z = center.z;
            if (miniature) {
                const auto color = grid.walls.count(cell) ? wall : floor;
                draw({{center, {1, 1, 1}}, {color}, MeshKind::Floor});
                continue;
            }
            if (grid.walls.count(cell)) {
                const bool cut = projection && wallOccludesFloor(grid, cell, *projection);
                if (cut) {
                    if (shadow) continue;
                    draw({{{x, cutHeight * 0.5F, z}, {1, cutHeight, 1}}, footing}, Mat4::identity(), Surface::Wall);
                    const float top = room.wallHeight(row);
                    ghosts.push_back({{{x, (top + cutHeight) * 0.5F, z}, {1, top - cutHeight, 1}}, {wall}});
                    continue;
                }
                const float layer = shadow ? room.wallHeight(row) : 1.0F;
                for (float y = layer * 0.5F; y < room.wallHeight(row); y += layer) {
                    draw({{{x, y, z}, {1, layer, 1}}, stone}, Mat4::identity(), Surface::Wall);
                }
                if ((column == 0 || column == room.width - 1) && (row == 0 || row == room.height - 1)) {
                    const float px = x + (column ? 0.49F : -0.49F);
                    const float pz = z + (row ? 0.49F : -0.49F);
                    draw({{{px, 1.50F, pz}, {0.36F, 2.80F, 0.36F}}, trim, MeshKind::Prism});
                    draw({{{px, 0.10F, pz}, {0.46F, 0.20F, 0.46F}}, trim, MeshKind::Frustum});
                    draw({{{px, 2.92F, pz}, {0.46F, 0.20F, 0.46F}, 0, 3.14159265F}, trim, MeshKind::Frustum});
                }
                // 厚墙在最靠近通道的一排挂灯，避开窗口和相邻灯具。
                if (row <= room.height / 2 && row + 1 < room.height && !grid.walls.count({column, row + 1})) {
                    if (room.width >= 6 && column == room.width / 2) {
                        draw({{{x, 1.56F, z + 0.51F}, {0.76F, 0.62F, 0.07F}}, trim, MeshKind::Window});
                    } else if (column - lastLamp >= lampSpacing) {
                        drawLamp(center, room, trim);
                        lastLamp = column;
                    }
                }
                continue;
            }

            const float check = (row + column) % 2 ? 0.94F : 1.0F;
            if (!shadow) draw({{center, {0.975F, 1, 0.975F}}, {floor * check, 28, 0, TextureKind::Tile}, MeshKind::Floor});
            // 门框只占底层，通道上方敞开。
            if (column && row && column + 1 < room.width && row + 1 < room.height) continue;
            for (const auto side : {parabox::Vec{0, 1}, {1, 0}, {0, -1}, {-1, 0}}) {
                if (grid.contains(cell + side)) continue;
                const auto edge = center + position(side) * 0.455F;
                const auto yaw = std::atan2(static_cast<float>(side.x), static_cast<float>(side.y));
                const bool cut = projection && dot(position(side), projection->ray) < -0.0001F;
                const Transform doorway{edge + Vec3{0, doorHeight * 0.5F, 0}, {0.96F, doorHeight, 0.16F}, yaw};
                if (openings && pass == BoardPass::Main && grid.exitBox >= 0) {
                    const Transform curtain{doorway.position, {0.82F, 1, 1.22F}, yaw, 1.570796327F};
                    openings->push_back({curtain.matrix(), wall});
                }
                if (cut) {
                    if (shadow) continue;
                    draw({{edge + Vec3{0, cutHeight * 0.5F, 0}, {0.96F, cutHeight, 0.16F}, yaw}, footing});
                    ghosts.push_back({doorway, {wall}, MeshKind::Door});
                } else {
                    draw({doorway, {wall, 30, 0.38F, TextureKind::BrushedMetal}, MeshKind::Door});
                }
            }
        }
    }

    if (shadow) return ghosts;
    const auto goals = [&](const std::set<parabox::Vec>& cells, bool player) {
        for (const auto cell : cells) {
            drawGoal(position(cell), player, base, win, miniature);
        }
    };
    goals(grid.boxGoals, false);
    goals(grid.playerGoals, true);
    if (ghosts.empty()) return ghosts;
    const auto distanceSquared = [&](const Entity& ghost) {
        const auto offset = ghost.transform.position - projection->eye;
        return dot(offset, offset);
    };
    std::stable_sort(ghosts.begin(), ghosts.end(), [&](const Entity& a, const Entity& b) {
        return distanceSquared(a) > distanceSquared(b);
    });
    return ghosts;
}

void RoomGeometry::drawGoal(Vec3 center, bool player, Vec3 base, float win, bool miniature) const {
    const auto tint = linearRgb(player ? hsvToRgb(0.9F, 0.74F, 1) : crateColor);
    const Material glow{tint + Vec3{0.42F, 0.42F, 0.42F} * win, 30, 0.48F};
    const Material inset{base * (1 - win) + glow.color * win};
    const float angle = player ? 0.785398F * (1 - win) : 0;
    const auto model = Mat4::translate(center) * Mat4::rotate({0, 1, 0}, angle);
    const auto square = [&](float size, float y, Material material) {
        draw({{{0, y, 0}, {size, 1, size}}, material, MeshKind::Floor}, model);
    };
    if (player) {
        square(0.67F + 0.43F * win, 0.016F, glow);
        square(0.53F, 0.018F, inset);
        square(0.38F, 0.020F, glow);
        square(0.23F, 0.022F, inset);
    } else {
        square(0.88F + 0.1F * win, 0.016F, glow);
        square(miniature ? 0.56F : 0.70F, 0.018F, inset);
    }
}

void RoomGeometry::drawPlayer(const Mat4& model) const {
    const Material shell{linearRgb(playerColor), 45, 0.12F};
    draw({{}, shell}, model, Surface::Player);
}

void RoomGeometry::drawCrate(const Mat4& model) const {
    const auto orange = linearRgb(crateColor);
    const Material wood{orange, 22, 0.05F, TextureKind::WoodCrate};
    const Material gold{linearRgb(hsvToRgb(0.11F, 0.65F, 1)), 34, 0.10F, TextureKind::BrushedMetal};
    draw({{{0, 0.50F, 0}, {0.90F, 0.94F, 0.90F}}, wood}, model);
    draw({{{0, 0.04F, 0}, {0.94F, 0.08F, 0.94F}}, gold}, model);
    draw({{{0, 0.94F, 0}, {0.94F, 0.08F, 0.94F}}, gold}, model);
    draw({{{0, 0.985F, 0}, {0.84F, 0.03F, 0.84F}}, wood}, model);
}

void RoomGeometry::drawPortalBody(const Mat4& model, RoomColors colors, const parabox::Room* grid, bool flip,
                                  std::vector<Opening>* openings) const {
    const auto [floor, wall] = colors;
    const Material body{wall, 38, 0.08F, TextureKind::BrushedMetal};
    const Material recess{floor * 0.065F, 16};

    draw({{{0, 0.05F, 0}, {0.96F, 0.10F, 0.96F}}, body}, model);
    draw({{{0, 0.50F, 0}, {0.72F, 0.80F, 0.72F}}, recess}, model);
    draw({{{0, 0.95F, 0}, {0.96F, 0.10F, 0.96F}}, body}, model);

    for (const auto side : {parabox::Vec{0, 1}, {1, 0}, {0, -1}, {-1, 0}}) {
        const bool lateral = side.x != 0;
        const int length = grid ? (lateral ? grid->height : grid->width) : 3;
        const auto isWall = [&](int i) {
            if (!grid) return i != 1;
            parabox::Vec cell = lateral ? parabox::Vec{side.x < 0 ? 0 : grid->width - 1, i}
                                        : parabox::Vec{i, side.y < 0 ? 0 : grid->height - 1};
            if (flip) cell.x = grid->width - 1 - cell.x;
            return grid->walls.count(cell) != 0;
        };
        // 合并连续墙段，避免同一平面在推箱时出现细缝。
        for (int i = 0; i < length;) {
            const int start = i;
            const bool solid = isWall(i++);
            while (i < length && isWall(i) == solid) ++i;
            const float span = 0.96F * (i - start) / length;
            const float along = 0.48F * (start + i) / length - 0.48F;
            const auto segment = [&](float offset, float y, float thickness, float height, Material material) {
                const Vec3 center = lateral ? Vec3{side.x * offset, y, along}
                                            : Vec3{along, y, side.y * offset};
                const Vec3 size = lateral ? Vec3{thickness, height, span} : Vec3{span, height, thickness};
                draw({{center, size}, material}, model);
            };
            if (solid) {
                segment(0.42F, 0.50F, 0.12F, 0.80F, body);
            } else {
                segment(0.36F, 0.50F, 0.012F, 0.80F, recess);
                segment(0.453F, 0.11F, 0.05F, 0.02F, {wall, 32, 0.48F});
                if (openings) {
                    const Vec3 center = lateral ? Vec3{side.x * 0.485F, 0.55F, along}
                                                : Vec3{along, 0.55F, side.y * 0.485F};
                    const float yaw = std::atan2(float(side.x), float(side.y));
                    // 窄入口的光边铺到两侧门框，俯视时仍可辨认入口朝向。
                    const float width = std::min(0.96F - 2 * std::abs(along), std::max(span, 0.36F));
                    const Transform plane{center, {width, 1, 0.92F}, yaw, 1.570796327F};
                    openings->push_back({model * plane.matrix(), wall});
                }
            }
        }
    }
}

void RoomGeometry::drawPortalTop(const Mat4& model, RoomColors colors) const {
    draw({{{0, 1.002F, 0}, {0.96F, 1, 0.96F}}, {colors.floor}, MeshKind::Floor}, model);
}

void RoomGeometry::drawDecorations(const Level& level, int index, const WallProjection* projection) const {
    const auto& room = level.rooms.at(index);
    const auto& grid = level.solver.room(index);
    for (const auto& entity : room.decorations) {
        const auto& p = entity.transform.position;
        const bool wing = p.x < -0.5F || p.x > room.width - 0.5F;
        if (projection && level.id == "l21-gallery" && !entity.exhibit && (wing || p.y >= room.wallHeight())) {
            // 墙顶展品随脚下的墙让出视线，两翼各按侧墙中点整体裁切，避免只剩悬空的展品。
            const int x = int(std::round(std::clamp(p.x, 0.0F, room.width - 1.0F)));
            const int z = wing ? room.height / 2 : int(std::round(std::clamp(p.z, 0.0F, room.height - 1.0F)));
            if (grid.walls.count({x, z}) && wallOccludesFloor(grid, {x, z}, *projection)) continue;
        }
        if (entity.exhibit) {
            draw({{{p.x, -0.18F, p.z}, {0.98F, 0.16F, 0.98F}},
                  {{0.066F, 0.102F, 0.17F}, 36}, MeshKind::Cylinder});
        }
        draw(entity);
    }
}

}
