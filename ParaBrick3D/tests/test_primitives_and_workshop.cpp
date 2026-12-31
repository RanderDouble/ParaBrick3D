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

void checkResize() {
    using parabox::Vec;
    for (const bool child : {false, true}) {
        auto level = makeBlankLevel();
        auto& solver = level.solver;
        if (child) assert(level.paint({7, 3}, Brush::Portal));
        for (int i = 0; i < (child ? 3 : 1); ++i) assert(solver.move(0, {1, 0}));
        const int id = solver.spot(0).room;
        assert(id == (child ? 1 : 0));
        const auto initial = solver.room(id);
        const auto other = solver.room(1 - id);
        Workshop workshop;
        workshop.active = true;
        workshop.enterRoom(level);
        const auto edit = [&](Action action) { return workshop.edit(level, action, 1.570796327F); };
        const auto next = child ? Action::ButtonX : Action::NextItem;
        for (int i = 0; i < 7; ++i) edit(next);
        assert(workshop.brush == Brush::Size && workshop.previewIndex() == 7);
        assert(edit(child ? Action::Start : Action::Showcase) == EditResult::NewLevel);
        workshop.cursor = {initial.width - 1, initial.height - 1};
        assert(!level.paint(workshop.cursor, Brush::Size));
        for (auto action : {Action::ButtonA, Action::ButtonB, Action::Confirm, Action::Undo}) {
            assert(edit(action) == EditResult::None);
        }
        assert(solver.stepCount() && solver.room(id).walls == initial.walls);

        const auto resize = [&](Action action, int width, int height) {
            assert(edit(action) == EditResult::GridChanged);
            const auto& grid = solver.room(id);
            const auto& scene = level.rooms[id];
            assert(grid.width == width && grid.height == height);
            assert(scene.width == width && scene.height == height);
            assert(close(scene.point.vector.x, width * 0.65F) && close(scene.point.vector.z, height * 0.55F));
            assert(!solver.stepCount() && !solver.undo() && grid.contains(workshop.cursor));
            assert(grid.contains(solver.spot(0).cell) && !grid.walls.count(solver.spot(0).cell));
            for (const auto cell : grid.walls) assert(grid.contains(cell));
        };
        const auto checkWalls = [&] {
            const auto& grid = solver.room(id);
            for (int x = 0; x < grid.width; ++x) {
                for (int y = 0; y < grid.height; ++y) {
                    const bool border = !x || !y || x == grid.width - 1 || y == grid.height - 1;
                    const bool entrance = child && (x == 2 || y == 2);
                    assert(grid.walls.count({x, y}) == (border && !entrance));
                }
            }
        };
        for (int w = initial.width + 1; w <= 13; ++w) resize(Action::Right, w, initial.height);
        checkWalls();
        for (int h = initial.height + 1; h <= 11; ++h) resize(Action::Down, 13, h);
        checkWalls();
        assert(edit(Action::Right) == EditResult::None && edit(Action::Down) == EditResult::None);
        for (int w = 12; w >= initial.width; --w) resize(Action::Left, w, 11);
        for (int h = 10; h >= initial.height; --h) resize(Action::Up, initial.width, h);
        assert(solver.room(id).walls == initial.walls);
        if (child) {
            assert(solver.move(0, {-1, 0}) && solver.spot(0).room == 0);
            assert(solver.move(0, {1, 0}) && solver.spot(0).room == 1);
        }
        for (int w = initial.width - 1; w >= 3; --w) resize(Action::Left, w, initial.height);
        for (int h = initial.height - 1; h >= 3; --h) resize(Action::Up, 3, h);
        assert(edit(Action::Left) == EditResult::None && edit(Action::Up) == EditResult::None);
        assert((workshop.cursor == Vec{2, 2}));
        assert(solver.room(1 - id).walls == other.walls && solver.room(1).exitBox == (child ? 1 : -1));
        edit(next);
        assert(workshop.brush == Brush::Wall);
    }

    auto level = makeBlankLevel();
    auto& solver = level.solver;
    assert(level.paint({8, 1}, Brush::Crate) && level.paint({7, 3}, Brush::Portal));
    for (int i = 0; i < 3; ++i) assert(solver.move(0, {1, 0}));
    assert(solver.spot(0).room == 1);
    assert(level.paint({1, 1}, Brush::PlayerGoal) && level.paint({1, 2}, Brush::BoxGoal));
    assert(solver.move(0, {-1, 0}) && solver.spot(0).room == 0);
    assert(level.paint({2, 5}, Brush::Portal) && solver.room(2).exitBox == 3);
    assert(level.paint({6, 2}, Brush::Crate) && level.paint({6, 1}, Brush::BoxGoal));
    assert(level.paint({6, 2}, Brush::PlayerGoal));
    assert(level.paint({8, 0}, Brush::BoxGoal) && level.paint({3, 6}, Brush::PlayerGoal));
    // 同时裁掉前两个箱子，保留新边上的玩家、木箱、目标和另一间子房的入口。
    assert(level.resizeRoom(-2, -1));
    assert(solver.entities().size() == 3 && solver.room(1).exitBox == -1);
    assert(solver.room(1).boxGoals.empty() && solver.room(1).playerGoals.empty());
    assert(solver.room(2).exitBox == 1 && solver.entities()[1].inside == 2);
    assert(solver.room(0).boxGoals.size() == 1 && solver.room(0).playerGoals.size() == 1);
    for (const Vec cell : {Vec{6, 3}, {6, 2}, {6, 1}, {2, 5}}) assert(!solver.room(0).walls.count(cell));
    assert(!solver.isWin() && solver.move(0, {0, -1}) && solver.isWin());
    assert(solver.undo() && !solver.isWin());

    level = makeBlankLevel();
    assert(level.paint({8, 6}, Brush::Player) && level.paint({7, 5}, Brush::Portal));
    assert(level.resizeRoom(-1, -1));
    assert((solver.spot(0).cell == Vec{7, 5}) && !solver.room(0).walls.count({7, 5}));
    assert(solver.entities().size() == 1 && solver.room(1).exitBox == -1);
    assert(level.paint({6, 4}, Brush::Wall) && level.resizeRoom(-1, -1));
    assert((solver.spot(0).cell == Vec{6, 4}) && !solver.room(0).walls.count({6, 4}));

    level = makeBlankLevel();
    assert(level.paint({8, 0}, Brush::BoxGoal) && level.paint({0, 6}, Brush::Crate));
    assert(level.resizeRoom(4, 4));
    assert(!solver.room(0).walls.count({8, 0}) && !solver.room(0).walls.count({0, 6}));
    assert(solver.room(0).walls.count({11, 0}) && solver.room(0).walls.count({0, 9}));
    Workshop workshop;
    workshop.enterRoom(level);
    workshop.cursor = {12, 10};
    workshop.edit(level, Action::ModelTool);
    workshop.edit(level, Action::Confirm);
    workshop.edit(level, Action::LightTool);
    for (const auto action : {Action::Right, Action::Down, Action::Raise}) workshop.edit(level, action);
    const auto& room = level.rooms[0];
    const auto light = room.point.vector;
    assert(level.resizeRoom(-1, -1));
    assert(room.point.vector.x == light.x && room.point.vector.y == light.y && room.point.vector.z == light.z);
    assert(room.decorations.size() == 1 && room.decorations.front().transform.position.x == 12);
    assert(level.resizeRoom(-9, -7));
    assert(room.point.vector.x < light.x && room.point.vector.z < light.z && room.point.vector.y == light.y);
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
    assert(workshop.tool == Tool::File && workshop.fileAction == FileAction::SaveLevel);
    assert(edit(Action::ButtonA) == EditResult::ExecuteFile);
    edit(Action::ButtonX);
    assert(workshop.fileAction == FileAction::LoadLevel);
    edit(Action::Up);
    edit(Action::Up);
    assert(workshop.fileAction == FileAction::Replay);
    edit(Action::Down);
    assert(workshop.fileAction == FileAction::SaveLevel);
    edit(Action::NextItem);
    assert(workshop.fileAction == FileAction::LoadLevel && edit(Action::Confirm) == EditResult::ExecuteFile);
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
    assert(workshop.tool == Tool::File);
    edit(Action::LeftShoulder);
    assert(workshop.tool == Tool::Light);
    edit(Action::RightShoulder);
    assert(workshop.tool == Tool::File);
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
    assert(objects.size() == objectKinds.size() && workshop.item == 0);
    edit(Action::Undo);
    edit(Action::Reset);
    assert(objects.size() == 9 && workshop.selection == 8 && solver.stepCount() == 1);
    edit(Action::ButtonA);
    assert(objects.size() == objectKinds.size() && workshop.selection == 9);
    edit(Action::NextObject);
    assert(workshop.selection == 0);
    edit(Action::TransformTool);
    assert(workshop.tool == Tool::Transform);
    auto& t = objects.front().transform;
    const auto original = t.position;
    edit(Action::Confirm);
    assert(t.position.y == original.y);
    edit(Action::Undo);
    assert(objects.size() == objectKinds.size() && t.position.y == original.y);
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
    assert(objects.size() == objectKinds.size() && close(material.emission, 0.1F));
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
        assert(objects.size() == objectKinds.size() && light->vector.y == before.vector.y);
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
    for (std::size_t i = 0; i < objectKinds.size(); ++i) edit(Action::Undo);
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
    workshop.edit(level, Action::LevelTool);
    workshop.brush = Brush::Size;
    const int width = room.width;
    assert(workshop.edit(level, Action::Right, quarter) == EditResult::GridChanged);
    assert(room.width == width + 1 && level.solver.spot(0).flip);
}

}

int main(int, char** argv) {
    for (const auto kind : {MeshKind::Cube, MeshKind::Sphere, MeshKind::Cylinder, MeshKind::Cone,
                            MeshKind::Prism, MeshKind::Frustum, MeshKind::Floor}) checkMesh(kind);
    const auto levels = assetsDirectory(argv[0]) / "levels";
    checkPainting();
    checkResize();
    checkGamepad();
    checkTextures();
    checkDirections(loadLevel(levels / "l01-enter-two-sides.json"));
    checkEditing(loadLevel(levels / "l01-enter-two-sides.json"));
    checkMirror(loadLevel(levels / "l17-flip-first.json"));
    std::cout << "Primitives, texture maps, workshop edits, orbit and mirrored controls passed\n";
}
