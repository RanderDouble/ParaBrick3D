#include "renderer/Screenshot.hpp"
#include "scene/ObjIO.hpp"
#include "scene/Workshop.hpp"

#undef NDEBUG
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>

namespace {

using namespace parabrick;
namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;

void checkMesh(const ObjMesh& mesh) {
    assert(!mesh.vertices.empty() && mesh.vertices.size() % 3 == 0);
    Vec3 low{1, 1, 1}, high{-1, -1, -1};
    for (const auto& v : mesh.vertices) {
        assert(std::abs(dot(v.normal, v.normal) - 1) < 1e-5F);
        const auto p = v.position;
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    }
    const auto span = high - low;
    assert(std::abs(std::max({span.x, span.y, span.z}) - 1) < 1e-5F);
    assert(dot(low + high, low + high) < 1e-10F);
    for (std::size_t i = 0; i < mesh.vertices.size(); i += 3) {
        const auto* v = mesh.vertices.data() + i;
        const auto n = cross(v[1].position - v[0].position, v[2].position - v[0].position);
        assert(dot(n, n) > 0);
    }
    std::size_t end = 0;
    for (const auto& part : mesh.parts) {
        assert(part.first == end && part.count && part.count % 3 == 0);
        end += part.count;
    }
    assert(end == mesh.vertices.size());
}

void checkObj(const fs::path& assets, const fs::path& temp, Level& level) {
    const auto crystal = std::make_shared<ObjMesh>(ObjIO::loadObj(assets / "models/crystal.obj"));
    checkMesh(*crystal);
    assert(crystal->vertices.size() == 72 && crystal->parts.size() == 3);
    assert(crystal->parts[0].material.shininess == 112 && crystal->parts[1].material.color.z == 0.82F);
    const auto pillar = ObjIO::loadObj(assets / "models/pillar.obj");
    checkMesh(pillar);
    assert(pillar.vertices.size() == 132);
    const auto faces = temp / "faces.obj";
    std::ofstream(faces) << "mtllib absent.mtl\nusemtl missing\nv 1 0 0\nv 2 0 0\nv 2 1 0\nv 1 1 0\n"
                            "vt 0 0\nvn 0 0 4\nf -4 -3/1 -2//-1 -1/1/1 # quad\nf 1 1 1\n";
    const auto quad = ObjIO::loadObj(faces);
    checkMesh(quad);
    assert(quad.vertices.size() == 6 && quad.parts[0].material.color.x == 1);
    for (const auto* face : {"1 2 0", "1 2 -4", "1 1 1", "1//2 2 3", "1 2", "1x 2 3"}) {
        std::ofstream(faces) << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf " << face << '\n';
        try {
            ObjIO::loadObj(faces);
            assert(false);
        } catch (const std::runtime_error& error) {
            assert(std::string(error.what()).find("faces.obj:4") != std::string::npos);
        }
    }

    auto& objects = level.rooms.front().decorations;
    for (std::size_t i = 0; i < objectKinds.size(); ++i) {
        objects.push_back(workshopObject(i, {static_cast<float>(i), 0.1F, 2}));
    }
    objects.front().exhibit = true;
    const auto base = temp / "exports/base.obj";
    ObjIO::exportRoomObj(level, 0, base);
    const auto original = ObjIO::loadObj(base);
    checkMesh(original);
    objects.push_back({{{3, 1, 2}, {1.5F, 1.1F, 0.8F}, 0.2F, -0.5F, 0.1F},
                       {{0.2F, 0.6F, 0.9F}, 67, 0.33F, TextureKind::WoodCrate},
                       MeshKind::CustomObj, false, "assets/models/crystal.obj", crystal});
    const auto file = temp / "exports/room.obj";
    ObjIO::exportRoomObj(level, 0, file);
    assert(fs::file_size(file) && fs::file_size(temp / "exports/room.mtl"));
    const auto exported = ObjIO::loadObj(file);
    checkMesh(exported);
    assert(exported.vertices.size() == original.vertices.size() + crystal->vertices.size());
    assert(exported.parts.back().material.shininess == 67 && exported.parts.back().material.color.y == 0.6F);
    std::cout << "OBJ round-trip: " << exported.vertices.size() / 3 << " triangles\n";
}

void compareLevels(const Level& before, const Level& after) {
    assert(before.id == after.id && before.title == after.title && before.rooms.size() == after.rooms.size());
    const auto same = [](Vec3 a, Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; };
    const auto light = [&](Light a, Light b) {
        assert(same(a.vector, b.vector) && same(a.color, b.color) && a.intensity == b.intensity);
    };
    for (std::size_t i = 0; i < before.rooms.size(); ++i) {
        const auto& a = before.rooms[i];
        const auto& b = after.rooms[i];
        assert(a.name == b.name && a.displayName == b.displayName && same(a.hsv, b.hsv));
        assert(a.width == b.width && a.height == b.height && a.decorations.size() == b.decorations.size());
        const auto& grid = before.solver.room(i);
        const auto& restored = after.solver.room(i);
        assert(grid.walls == restored.walls && grid.exitBox == restored.exitBox);
        assert(grid.boxGoals == restored.boxGoals && grid.playerGoals == restored.playerGoals);
        light(a.directional, b.directional);
        light(a.point, b.point);
        for (std::size_t j = 0; j < a.decorations.size(); ++j) {
            const auto& left = a.decorations[j];
            const auto& right = b.decorations[j];
            assert(left.transform.matrix().values == right.transform.matrix().values);
            assert(left.mesh == right.mesh && left.exhibit == right.exhibit && left.customMesh == right.customMesh);
            if (left.geometry) assert(right.geometry && left.geometry->vertices.size() == right.geometry->vertices.size());
            const auto& m = left.material;
            const auto& n = right.material;
            assert(same(m.color, n.color) && m.shininess == n.shininess && m.emission == n.emission && m.texture == n.texture);
        }
    }
    const auto& a = before.solver.entities();
    const auto& b = after.solver.entities();
    assert(a.size() == b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        assert(a[i].spot == b[i].spot && a[i].inside == b[i].inside && a[i].movable == b[i].movable);
    }
}

void checkReplay(const fs::path& file, Level& level) {
    level.rooms[0].directional = {{1, 2, -3}, {0.5F, 0.8F, 0.9F}, 2.3F};
    level.rooms[1].point = {{3, 1.25F, 2}, {1, 0.2F, 0.9F}, 0.4F};
    level.rooms[1].decorations.push_back(workshopObject(3, {2, 0, 3}));
    saveLevelJson(level, file);
    const auto data = nlohmann::json::parse(std::ifstream(file));
    assert(data.at("status") == "prototype_verified" && data.at("format_version") == "1.0");
    auto loaded = loadSavedLevel(file);
    compareLevels(level, loaded);
    auto& solver = loaded.solver;
    const parabox::Vec right{1, 0}, left{-1, 0};
    assert(!solver.move(0, {}) && solver.moveDirs().empty());
    for (int i = 0; i < 4; ++i) assert(solver.move(0, right));
    assert(solver.spot(0).room == 1 && solver.spot(0).flip && solver.moveDirs().size() == 4);
    assert(solver.undo() && solver.moveDirs().size() == 3 && solver.spot(0).room == 0);
    const auto turn = solver.move(0, right);
    assert(turn);
    solver.apply(*turn, false);
    solver.apply(*turn, true);
    for (int i = 0; i < 3; ++i) assert(solver.move(0, left));
    assert(solver.isWin());
    const auto dirs = solver.moveDirs();
    assert(dirs == std::vector<parabox::Vec>({right, right, right, right, left, left, left}));
    saveLevelJson(loaded, file);
    const auto won = loadSavedLevel(file);
    compareLevels(loaded, won);
    assert(won.solver.isWin() && won.solver.moveDirs().empty());
    solver.reset();
    assert(!solver.isWin() && solver.moveDirs().empty());
    for (auto direction : dirs) assert(solver.move(0, direction));
    assert(solver.isWin() && solver.moveDirs() == dirs);
    compareLevels(loaded, won);
}

void checkPng(const fs::path& file) {
    constexpr int width = 257, height = 91;
    Bytes image(width * height * 4);
    for (std::size_t i = 0; i < image.size(); ++i) image[i] = i % 251;
    assert(saveRgbaPng(file, width, height, image.data()));
    std::ifstream input(file, std::ios::binary);
    const Bytes png(std::istreambuf_iterator<char>(input), {});
    const Bytes signature{137, 80, 78, 71, 13, 10, 26, 10};
    assert(png.size() >= signature.size() && std::equal(signature.begin(), signature.end(), png.begin()));
    const auto word = [&](std::size_t pos) {
        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i) value = value * 256 + png.at(pos + i);
        return value;
    };
    std::size_t pos = 8;
    for (const std::string type : {"IHDR", "IDAT", "IEND"}) {
        const auto length = word(pos);
        pos += 4;
        assert(pos + length + 8 <= png.size());
        assert(std::equal(type.begin(), type.end(), png.begin() + pos));
        if (type == "IHDR") assert(length == 13 && word(pos + 4) == width && word(pos + 8) == height);
        if (type == "IDAT") assert(length == 6 + height * (width * 4 + 1) + 10);
        if (type == "IEND") assert(!length);
        std::uint32_t crc = 0xffffffffU;
        for (std::size_t i = pos; i < pos + length + 4; ++i) {
            crc ^= png[i];
            for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320U : 0U);
        }
        pos += 4 + length;
        assert(word(pos) == ~crc);
        pos += 4;
    }
    assert(pos == png.size());
}

}

int main(int, char** argv) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto temp = fs::temp_directory_path() / ("parabrick-io-" + std::to_string(stamp));
    if (!fs::create_directory(temp)) throw std::runtime_error("cannot create test directory");
    try {
        const auto assets = assetsDirectory(argv[0]);
        const auto file = temp / "exports/custom_level.json";
        for (auto id : levelIds) {
            const auto builtin = loadLevel(assets / "levels" / (std::string(id) + ".json"));
            saveLevelJson(builtin, file);
            compareLevels(builtin, loadSavedLevel(file));
        }
        auto level = makeBlankLevel();
        saveLevelJson(level, file);
        compareLevels(level, loadSavedLevel(file));
        assert(level.resizeRoom(1, 1) && level.paint({1, 2}, Brush::Wall));
        assert(level.paint({8, 3}, Brush::Portal) && level.paint({5, 2}, Brush::Crate));
        assert(level.paint({5, 2}, Brush::BoxGoal) && level.paint({8, 3}, Brush::BoxGoal));
        auto grids = level.solver.rooms();
        auto entities = level.solver.entities();
        grids[1].playerGoals.insert({1, 2});
        entities[1].movable = false;
        entities[1].spot.flip = true;
        level.solver = {grids, entities};
        checkObj(assets, temp, level);
        checkReplay(file, level);
        checkPng(temp / "shots/test.png");
    } catch (...) {
        fs::remove_all(temp);
        throw;
    }
    fs::remove_all(temp);
    assert(!fs::exists(temp));
}
