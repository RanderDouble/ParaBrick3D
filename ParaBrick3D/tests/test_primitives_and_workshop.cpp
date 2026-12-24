#include "renderer/Primitives.hpp"
#include "renderer/Textures.hpp"
#include "scene/Animation.hpp"
#include "scene/Workshop.hpp"

#undef NDEBUG
#include <cassert>
#include <cmath>
#include <iostream>

namespace {

using namespace parabrick;

bool close(float a, float b) {
    return std::abs(a - b) < 0.00001F;
}

void checkMesh(MeshKind mesh) {
    const auto vertices = primitiveVertices(mesh);
    assert(!vertices.empty() && vertices.size() % 3 == 0);
    float minY = 1, maxY = -1;
    for (const auto& vertex : vertices) {
        const auto p = vertex.position;
        for (const auto component : {p.x, p.y, p.z}) {
            assert(std::isfinite(component) && std::abs(component) <= 0.50001F);
        }
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
        const auto n = vertex.normal;
        const float length = std::sqrt(dot(n, n));
        assert(std::isfinite(length) && std::abs(length - 1) < 0.001F);
        if (mesh == MeshKind::Sphere) assert(close(dot(p, n), 0.5F));
        if (mesh == MeshKind::Frustum) {
            const float edge = p.y > 0 ? 0.28F : 0.5F;
            assert(close(std::abs(p.x), edge) && close(std::abs(p.z), edge));
        }
        if (mesh == MeshKind::Prism || mesh == MeshKind::Cylinder || mesh == MeshKind::Cone) {
            const auto radius = std::sqrt(p.x * p.x + p.z * p.z);
            assert(close(radius, 0) || close(radius, 0.5F));
            if (mesh == MeshKind::Cone && n.y > 0) assert(close(n.y, 1 / std::sqrt(5.0F)));
        }
    }
    if (mesh == MeshKind::Floor) assert(minY == 0 && maxY == 0);
    else assert(minY == -0.5F && maxY == 0.5F);
    for (std::size_t i = 0; i < vertices.size(); i += 3) {
        const auto a = vertices[i].position;
        const auto normal = cross(vertices[i + 1].position - a, vertices[i + 2].position - a);
        assert(dot(normal, normal) > 1e-12F);
        if (mesh != MeshKind::Floor) assert(dot(normal, a) > 0);
        for (int j = 0; j < 3; ++j) {
            const auto n = vertices[i + j].normal;
            assert(dot(normal, n) > 0);
            if (mesh == MeshKind::Prism || mesh == MeshKind::Frustum || mesh == MeshKind::Cube) {
                assert(close(dot(normalized(normal), n), 1));
            }
        }
    }
}

void checkPainting() {
    using parabox::Vec;
    auto level = makeBlankLevel();
    auto& solver = level.solver;
    assert(level.id == "custom" && level.title == "自建关卡" && level.rooms.size() == 2);
    assert(level.rooms[0].name == "yard" && level.rooms[1].name == "workroom");
    assert(solver.room(0).width == 9 && solver.room(0).height == 7 && solver.room(0).walls.size() == 28);
    assert(solver.room(1).width == 5 && solver.room(1).height == 5 && solver.room(1).walls.size() == 12);
    for (const Vec edge : {Vec{0, 2}, {4, 2}, {2, 0}, {2, 4}}) assert(!solver.room(1).walls.count(edge));
    assert((solver.spot(0) == parabox::Spot{0, {4, 3}}));
    assert(!solver.isWin() && solver.entities().size() == 1 && solver.room(1).exitBox < 0);

    Workshop workshop;
    workshop.active = true;
    workshop.enterRoom(level);
    const auto edit = [&](Action action) { return workshop.edit(level, action); };
    const auto paint = [&](Brush brush, Vec cell) {
        workshop.brush = brush;
        workshop.cursor = cell;
        assert(edit(Action::Confirm) == EditResult::GridChanged);
        assert(!solver.stepCount() && !solver.undo());
    };
    assert(!level.paint({9, 3}, Brush::Wall));
    for (const auto brush : {Brush::Wall, Brush::Portal, Brush::Crate}) assert(!level.paint({4, 3}, brush));
    assert(!solver.room(0).walls.count({4, 3}) && solver.entities().size() == 1);
    paint(Brush::PlayerGoal, {4, 3});
    assert(solver.isWin());
    edit(Action::Undo);
    assert(!solver.isWin() && solver.entities().size() == 1);
    paint(Brush::Wall, {1, 1});
    paint(Brush::Crate, {1, 1});
    assert(!solver.room(0).walls.count({1, 1}) && solver.entities().size() == 2);
    paint(Brush::BoxGoal, {1, 1});
    assert(solver.isWin());
    paint(Brush::BoxGoal, {1, 1});
    assert(!solver.isWin());
    paint(Brush::PlayerGoal, {1, 1});
    paint(Brush::Wall, {1, 1});
    assert(solver.entities().size() == 1 && solver.room(0).playerGoals.empty());
    paint(Brush::Player, {1, 1});
    assert(!solver.room(0).walls.count({1, 1}));
    paint(Brush::Crate, {4, 3});
    paint(Brush::Player, {4, 3});
    assert((solver.entities().size() == 1 && solver.spot(0).cell == Vec{4, 3}));

    // 删除前面的箱子会改变出口编号，随后应能正常出入两个层级的子房。
    paint(Brush::Crate, {1, 1});
    paint(Brush::Portal, {7, 3});
    assert(solver.room(1).exitBox == 2);
    paint(Brush::Crate, {1, 1});
    assert(solver.room(1).exitBox == 1 && solver.entities()[1].inside == 1);
    paint(Brush::Portal, {7, 3});
    assert(solver.room(1).exitBox == -1 && solver.entities().size() == 1);
    paint(Brush::Portal, {7, 3});
    constexpr Vec right{1, 0}, left{-1, 0}, up{0, -1}, down{0, 1};
    for (int i = 0; i < 3; ++i) assert(solver.move(0, right));
    assert((solver.spot(0) == parabox::Spot{1, {0, 2}}));
    workshop.enterRoom(level);
    paint(Brush::Portal, {3, 1});
    assert(level.rooms.size() == 3 && solver.room(2).exitBox == 2 && solver.room(1).exitBox == 1);
    for (const auto dir : {right, up, right, right}) assert(solver.move(0, dir));
    assert(solver.spot(0).room == 2);
    assert(solver.move(0, left) && solver.spot(0).room == 1);
    solver.reset();
    assert((solver.spot(0) == parabox::Spot{1, {0, 2}}));
    paint(Brush::PlayerGoal, {1, 2});
    assert(solver.move(0, left) && solver.spot(0).room == 0);
    workshop.enterRoom(level);
    paint(Brush::Crate, {4, 2});
    paint(Brush::BoxGoal, {4, 1});
    const auto start = solver.spot(0);
    for (const auto dir : {left, left, up, down, right, right, right, right}) {
        assert(!solver.isWin() && solver.move(0, dir));
    }
    assert(solver.isWin() && solver.stepCount() == 8);
    assert(solver.undo() && !solver.isWin());
    solver.reset();
    assert(solver.spot(0) == start && !solver.stepCount() && !solver.isWin());
    assert((solver.spot(3).cell == Vec{4, 2}));
    // 删掉外廊唯一嵌套箱后，子房残留目标不再阻碍外廊通关。
    paint(Brush::Portal, {7, 3});
    assert(solver.room(1).playerGoals.empty());
    assert(solver.move(0, left) && solver.move(0, left) && solver.move(0, up));
    assert(solver.isWin());
}

void checkGamepad() {
    auto level = makeBlankLevel();
    Workshop workshop;
    workshop.active = true;
    workshop.enterRoom(level);
    const auto edit = [&](Action action) { return workshop.edit(level, action); };
    auto& room = level.rooms.front();
    assert(edit(Action::Start) == EditResult::NewLevel);
    edit(Action::Right);
    edit(Action::ButtonA);
    assert(room.decorations.empty() && level.solver.room(0).walls.count(workshop.cursor));
    edit(Action::ButtonB);
    assert(!level.solver.room(0).walls.count(workshop.cursor));
    for (std::size_t i = 0; i < brushNames.size(); ++i) {
        assert(workshop.previewIndex() == i);
        edit(Action::ButtonX);
    }
    assert(workshop.brush == Brush::Wall);
    edit(Action::RightShoulder);
    assert(workshop.tool == Tool::Model && edit(Action::Start) == EditResult::Showcase);
    assert(room.decorations.size() == 6);
    for (std::size_t i = 1; i <= 6; ++i) {
        edit(Action::Start);
        assert(workshop.selection == i % 6);
    }
    edit(Action::ButtonB);
    assert(room.decorations.size() == 5 && workshop.selected(room)->mesh == MeshKind::Sphere);
    edit(Action::ButtonX);
    edit(Action::ButtonA);
    assert(room.decorations.size() == 6 && workshop.selection == 5);
    edit(Action::RightShoulder);
    edit(Action::Start);
    assert(workshop.tool == Tool::Transform && !workshop.selection);
    auto& t = room.decorations.front().transform;
    const float y = t.position.y;
    edit(Action::ButtonA);
    assert(t.position.y > y);
    edit(Action::ButtonB);
    assert(close(t.position.y, y));
    edit(Action::ButtonX);
    edit(Action::ButtonB);
    assert(t.yaw < 0);
    edit(Action::ButtonX);
    edit(Action::ButtonA);
    assert(t.scale.y > t.scale.x);
    edit(Action::RightShoulder);
    edit(Action::Start);
    assert(workshop.tool == Tool::Material && workshop.selection == 1);
    edit(Action::ButtonX);
    edit(Action::ButtonA);
    const auto& material = workshop.selected(room)->material;
    assert(material.texture == TextureKind::Stone && material.emission > 0);
    edit(Action::ButtonB);
    assert(!material.emission);
    edit(Action::RightShoulder);
    assert(workshop.tool == Tool::Light && edit(Action::Start) == EditResult::ResetCamera);
    const auto point = room.point;
    edit(Action::ButtonA);
    assert(room.point.vector.y > point.vector.y);
    edit(Action::ButtonX);
    edit(Action::Down);
    assert(room.point.intensity < point.intensity);
    edit(Action::RightShoulder);
    assert(workshop.tool == Tool::Level);
}

void checkEditing(Level level) {
    auto& solver = level.solver;
    assert(solver.move(0, {1, 0}));
    Workshop workshop;
    workshop.active = true;
    workshop.enterRoom(level);
    const auto player = solver.spot(0);
    auto& room = level.rooms[player.room];
    auto& objects = room.decorations;
    const auto edit = [&](Action key) { workshop.edit(level, key); };
    assert(!workshop.selected(room));
    edit(Action::NextObject);
    edit(Action::LeftShoulder);
    assert(workshop.tool == Tool::Light);
    edit(Action::RightShoulder);
    assert(workshop.tool == Tool::Level);
    edit(Action::RightShoulder);
    assert(workshop.tool == Tool::Model);
    edit(Action::ButtonB);
    for (int i = 0; i < room.width; ++i) edit(Action::Left);
    for (int i = 0; i < room.height; ++i) edit(Action::Up);
    assert(workshop.cursor.x == 0 && workshop.cursor.y == 0);
    assert(close(workshop.cursorPosition(level).y, 3.03F));
    edit(Action::Right);
    edit(Action::Down);
    for (const auto kind : objectKinds) {
        edit(Action::Confirm);
        assert(workshop.selected(room) == &objects.back() && objects.back().mesh == kind);
        assert(objects.back().transform.position.x == 1 && objects.back().transform.position.z == 1);
        edit(Action::NextItem);
    }
    assert(objects.size() == 9 && workshop.item == 0);
    edit(Action::Undo);
    edit(Action::Reset);
    assert(objects.size() == 8 && workshop.selection == 7 && solver.stepCount() == 1);
    edit(Action::ButtonA);
    assert(objects.size() == 9 && workshop.selection == 8);
    edit(Action::NextObject);
    assert(workshop.selection == 0);
    edit(Action::TransformTool);
    assert(workshop.tool == Tool::Transform);
    auto& t = objects.front().transform;
    const auto original = t.position;
    edit(Action::Confirm);
    assert(t.position.y == original.y);
    edit(Action::Undo);
    assert(objects.size() == 9 && t.position.y == original.y);
    edit(Action::Right);
    edit(Action::Down);
    edit(Action::Raise);
    assert(close(t.position.x, original.x + 0.1F) && close(t.position.y, original.y + 0.1F));
    assert(close(t.position.z, original.z + 0.1F));
    edit(Action::NextItem);
    edit(Action::Right);
    edit(Action::Up);
    edit(Action::ButtonA);
    assert(t.yaw > 0 && t.pitch < 0 && t.roll < 0);
    const auto expected = Mat4::translate(t.position) * Mat4::rotate({0, 1, 0}, t.yaw)
                        * Mat4::rotate({1, 0, 0}, t.pitch) * Mat4::rotate({0, 0, 1}, t.roll)
                        * Mat4::scale(t.scale);
    assert(t.matrix().values == expected.values);
    edit(Action::ButtonX);
    assert(workshop.transformMode == TransformMode::Scale);
    for (int i = 0; i < 16; ++i) {
        edit(Action::Left);
        edit(Action::Down);
        edit(Action::Lower);
    }
    assert(t.scale.x == 0.15F && t.scale.y == 0.15F && t.scale.z == 0.15F);
    for (const float v : t.matrix().normalMatrix()) assert(std::isfinite(v));
    edit(Action::Right);
    edit(Action::Up);
    edit(Action::Raise);
    assert(close(t.scale.x, 0.25F) && close(t.scale.y, 0.25F) && close(t.scale.z, 0.25F));

    edit(Action::MaterialTool);
    const auto& material = objects.front().material;
    for (const auto action : {Action::NextItem, Action::ButtonX}) {
        assert(material.texture == TextureKind::None);
        for (const auto kind : {TextureKind::Stone, TextureKind::Tile, TextureKind::WoodCrate,
                                TextureKind::BrushedMetal, TextureKind::None}) {
            edit(action);
            assert(material.texture == kind && colorIndex(finishes, material.color) == 0);
            assert(objects.back().material.texture == TextureKind::None);
        }
    }
    edit(Action::Right);
    assert(colorIndex(finishes, material.color) == 1);
    edit(Action::Left);
    assert(colorIndex(finishes, material.color) == 0);
    edit(Action::Confirm);
    assert(material.emission == 0);
    edit(Action::Raise);
    edit(Action::Undo);
    assert(objects.size() == 9 && close(material.emission, 0.1F));
    edit(Action::Lower);
    assert(material.emission == 0);
    for (int i = 0; i < 24; ++i) {
        edit(Action::Up);
        edit(Action::Raise);
    }
    assert(material.shininess == 128 && material.emission == 2);
    for (int i = 0; i < 24; ++i) {
        edit(Action::Down);
        edit(Action::ButtonB);
    }
    assert(material.shininess == 4 && material.emission == 0);

    edit(Action::LightTool);
    for (const auto* light : {&room.point, &room.directional}) {
        assert(workshop.pointLight() == (light == &room.point));
        const auto before = *light;
        edit(Action::Down);
        edit(Action::Left);
        edit(Action::Confirm);
        assert(light->vector.y == before.vector.y);
        edit(Action::Undo);
        assert(objects.size() == 9 && light->vector.y == before.vector.y);
        edit(Action::Raise);
        assert(light->vector.z > before.vector.z && light->vector.x < before.vector.x);
        assert(light->vector.y > before.vector.y);
        edit(Action::NextItem);
        edit(Action::Raise);
        assert(light->intensity == before.intensity);
        edit(Action::Up);
        edit(Action::Right);
        assert(light->intensity > before.intensity);
        assert(colorIndex(lightColors, light->color) != colorIndex(lightColors, before.color));
        for (int i = 0; i < 16; ++i) edit(Action::Down);
        assert(light->intensity == 0);
        edit(Action::NextItem);
    }
    edit(Action::ModelTool);
    for (int i = 0; i < 9; ++i) edit(Action::Undo);
    assert(objects.empty() && !workshop.selected(room));
    edit(Action::Showcase);
    edit(Action::Showcase);
    assert(objects.size() == 6);
    for (std::size_t i = 0; i < 6; ++i) {
        assert(objects[i].mesh == objectKinds[i]);
        assert(objects[i].transform.position.z - 0.5F > room.height - 0.5F);
    }
    edit(Action::ButtonB);
    edit(Action::Showcase);
    assert(objects.size() == 6 && workshop.selected(room)->mesh == MeshKind::Cube);
    assert(solver.spot(0) == player && solver.stepCount() == 1 && solver.undo());
}

constexpr float quarter = 1.570796327F;

void checkDirections(Level level) {
    using parabox::Vec;
    constexpr Vec up{0, -1}, right{1, 0}, down{0, 1}, left{-1, 0};
    constexpr std::array directions{up, right, down, left};
    const std::array angles{OrbitCamera{}.yaw(), quarter, 2 * quarter, -quarter};
    for (int angle = 0; angle < 4; ++angle) {
        for (int key = 0; key < 4; ++key) {
            const auto actual = screenToGridDirection(directions[key], angles[angle]);
            const auto expected = directions[(key + 4 - angle) % 4];
            assert(actual == expected);
            assert((roomDirection(actual, true) == Vec{-expected.x, expected.y}));
        }
    }
    assert(screenToGridDirection(up, 0.78F) == up);
    assert(screenToGridDirection(up, 0.79F) == left);
    for (int i = 0; i < 4; ++i) {
        const float yaw = (i + 0.5F) * quarter;
        const auto a = screenToGridDirection(up, yaw);
        const auto b = screenToGridDirection(right, yaw);
        assert(a.x * b.y - a.y * b.x == 1);
    }
    assert(screenToGridDirection({}, quarter) == Vec{});

    Workshop workshop;
    workshop.enterRoom(level);
    auto& room = level.rooms.at(level.solver.spot(0).room);
    const auto edit = [&](Action action) { workshop.edit(level, action, quarter); };
    edit(Action::ModelTool);
    const auto initial = workshop.cursor;
    edit(Action::Up);
    assert(workshop.cursor == initial + left);
    edit(Action::Confirm);
    edit(Action::TransformTool);
    const auto& t = workshop.selected(room)->transform;
    const auto before = t;
    edit(Action::Right);
    assert(close(t.position.z, before.position.z - 0.1F) && t.position.x == before.position.x);
    edit(Action::NextItem);
    edit(Action::Up);
    assert(t.roll > 0 && !t.pitch);
    edit(Action::NextItem);
    edit(Action::Right);
    assert(close(t.scale.z, before.scale.z + 0.1F) && t.scale.x == before.scale.x);
    edit(Action::LightTool);
    const auto point = room.point;
    edit(Action::Up);
    assert(close(room.point.vector.x, point.vector.x - 0.25F));
    edit(Action::NextItem);
    edit(Action::Up);
    assert(room.point.intensity > point.intensity);
    edit(Action::NextItem);
    const auto sun = room.directional;
    edit(Action::Right);
    assert(close(room.directional.vector.z, sun.vector.z - 0.1F));
}

void checkTextures() {
    for (const auto kind : {TextureKind::Stone, TextureKind::Tile, TextureKind::WoodCrate,
                            TextureKind::BrushedMetal}) {
        const auto maps = generateTexture(kind);
        assert(maps.albedo.size() == 256 * 256 * 3 && maps.normal.size() == maps.albedo.size());
        const auto [low, high] = std::minmax_element(maps.albedo.begin(), maps.albedo.end());
        assert(*low > 0 && *high - *low > 35);
        bool relief = false;
        for (std::size_t i = 0; i < maps.normal.size(); i += 3) {
            const Vec3 n{maps.normal[i] / 127.5F - 1, maps.normal[i + 1] / 127.5F - 1,
                         maps.normal[i + 2] / 127.5F - 1};
            assert(n.z > 0 && std::abs(std::sqrt(dot(n, n)) - 1) < 0.007F);
            relief |= n.z < 0.99F;
        }
        assert(relief);
    }
}

void checkMirror(Level level) {
    for (const auto dir : {parabox::Vec{1, 0}, {0, 1}, {0, 1}, {1, 0}, {1, 0}}) {
        assert(level.solver.move(0, dir));
    }
    assert(level.solver.spot(0).flip);
    Workshop workshop;
    workshop.enterRoom(level);
    const int x = workshop.cursor.x;
    workshop.edit(level, Action::Right);
    assert(workshop.cursor.x == x - 1);
    workshop.edit(level, Action::Up, quarter);
    assert(workshop.cursor.x == x);
    workshop.edit(level, Action::Down, quarter);
    assert(workshop.cursor.x == x - 1);
    workshop.edit(level, Action::ModelTool);
    workshop.edit(level, Action::Confirm);
    workshop.edit(level, Action::TransformTool);
    workshop.edit(level, Action::Left);
    const auto& room = level.rooms[level.solver.spot(0).room];
    assert(close(workshop.selected(room)->transform.position.x, x - 0.9F));
}

}

int main(int, char** argv) {
    for (const auto kind : {MeshKind::Cube, MeshKind::Sphere, MeshKind::Cylinder, MeshKind::Cone,
                            MeshKind::Prism, MeshKind::Frustum, MeshKind::Floor}) checkMesh(kind);
    const auto levels = assetsDirectory(argv[0]) / "levels";
    checkPainting();
    checkGamepad();
    checkTextures();
    checkDirections(loadLevel(levels / "l01-enter-two-sides.json"));
    checkEditing(loadLevel(levels / "l01-enter-two-sides.json"));
    checkMirror(loadLevel(levels / "l17-flip-first.json"));
    std::cout << "Primitives, texture maps, workshop edits, orbit and mirrored controls passed\n";
}
