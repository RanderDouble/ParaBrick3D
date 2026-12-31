#include "scene/ObjIO.hpp"
#include "scene/Workshop.hpp"

#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>

namespace {

using namespace parabrick;
namespace fs = std::filesystem;

float squared(Vec3 v) { return dot(v, v); }

void checkSurface() {
    NurbsSurface surface;
    const auto& p = surface.controlPoints;
    const auto middle = (p[5] + p[6] + p[9] + p[10]) * 0.25F;
    assert(squared(surface.evaluate(0.5F, 0.5F).position - middle) < 1e-12F);
    for (std::size_t i = 0; i < surface.weights.size(); ++i) {
        assert(surface.weights[i] == 1);
        surface.weights[i] = 0.2F + i * 0.32F;
    }
    for (int row = 0; row <= 12; ++row) {
        for (int col = 0; col <= 12; ++col) {
            const float u = col / 12.0F, v = row / 12.0F;
            const auto sample = surface.evaluate(u, v);
            assert(std::abs(squared(sample.normal) - 1) < 1e-5F);
            if ((row == 0 || row == 12) && (col == 0 || col == 12)) {
                assert(squared(sample.position - surface.controlPoints[row + col / 4]) < 1e-12F);
            }
            // 单位坐标网逐个取出有理基函数，检验曲面点确为原控制点的凸组合。
            auto probe = surface;
            probe.controlPoints.fill({});
            float sum = 0;
            Vec3 convex{};
            for (std::size_t i = 0; i < surface.weights.size(); ++i) {
                probe.controlPoints[i].x = 1;
                const float basis = probe.evaluate(u, v).position.x;
                assert(basis >= 0);
                sum += basis;
                convex = convex + surface.controlPoints[i] * basis;
                probe.controlPoints[i].x = 0;
            }
            assert(std::abs(sum - 1) < 1e-5F && squared(convex - sample.position) < 1e-10F);
        }
    }
    float previous = 1;
    for (float weight : {0.2F, 1.0F, 2.0F, 5.0F}) {
        surface.weights[5] = weight;
        const auto distance = squared(surface.evaluate(0.37F, 0.42F).position - surface.controlPoints[5]);
        assert(distance < previous);
        previous = distance;
    }
    const auto mesh = tessellateNurbs(surface);
    assert(mesh.size() == 12 * 12 * 12);
    for (std::size_t i = 0; i < mesh.size(); i += 3) {
        const auto& a = mesh[i];
        const Vec3 n = cross(mesh[i + 1].position - a.position, mesh[i + 2].position - a.position);
        assert(dot(n, a.normal) > 0);
    }
}

void checkWorkshop(const fs::path& dir) {
    auto level = makeBlankLevel();
    Workshop workshop;
    workshop.enterRoom(level);
    auto& objects = level.rooms.front().decorations;
    const auto edit = [&](Action action) { workshop.edit(level, action, 1.570796327F); };
    edit(Action::ModelTool);
    edit(Action::Confirm);
    for (int i = 1; i < 10; ++i) edit(Action::ButtonX);
    edit(Action::ButtonA);
    auto& object = objects.back();
    assert(object.mesh == MeshKind::Nurbs && object.nurbs);
    edit(Action::TransformTool);
    edit(Action::Right);
    edit(Action::NextItem);
    edit(Action::Up);
    edit(Action::NextItem);
    edit(Action::Right);
    edit(Action::ButtonX);
    assert(workshop.transformMode == TransformMode::ControlPoint);
    const auto model = object.transform.matrix();
    const auto point = [&] { return model.transformPoint(object.nurbs->controlPoints[workshop.controlPoint]); };
    const auto before = point();
    edit(Action::Right);
    edit(Action::ButtonA);
    assert(squared(point() - before - Vec3{0, 0.1F, -0.1F}) < 1e-10F);
    const auto raised = point();
    workshop.edit(level, Action::Up, 0.6F);
    assert(squared(point() - raised + Vec3{std::sin(0.6F), 0, std::cos(0.6F)} * 0.1F) < 1e-10F);
    edit(Action::Start);
    for (int i = 1; i < 16; ++i) edit(Action::NextObject);
    assert(workshop.controlPoint == 5 && workshop.selection == 1);
    edit(Action::NextItem);
    assert(workshop.transformMode == TransformMode::Weight);
    edit(Action::Down);
    edit(Action::Right);
    assert(workshop.controlPoint == 10);
    for (int i = 0; i < 30; ++i) edit(Action::ButtonB);
    assert(object.nurbs->weights[10] == 0.2F);
    for (int i = 0; i < 30; ++i) edit(Action::Raise);
    assert(object.nurbs->weights[10] == 5);
    edit(Action::Lower);
    assert(object.nurbs->weights[10] == 4.8F);
    edit(Action::MaterialTool);
    edit(Action::NextItem);
    edit(Action::Up);
    edit(Action::ButtonA);
    edit(Action::Right);
    assert(object.material.shininess == 56 && object.material.texture == TextureKind::Stone);
    assert(object.material.emission > 0 && colorIndex(finishes, object.material.color) == 4);
    edit(Action::TransformTool);
    edit(Action::Start);
    assert(workshop.selection == 0 && workshop.transformMode == TransformMode::Move);
    for (int i = 0; i < 3; ++i) edit(Action::ButtonX);
    assert(workshop.transformMode == TransformMode::Move);

    const auto file = dir / "level.json";
    saveLevelJson(level, file);
    auto loaded = loadSavedLevel(file);
    const auto& restored = loaded.rooms.front().decorations.back();
    assert(restored.mesh == MeshKind::Nurbs && restored.nurbs && restored.nurbs != object.nurbs);
    assert(restored.nurbs->weights == object.nurbs->weights);
    for (int i = 0; i < 16; ++i) {
        assert(squared(restored.nurbs->controlPoints[i] - object.nurbs->controlPoints[i]) == 0);
    }
    const auto obj = dir / "room.obj";
    ObjIO::exportRoomObj(loaded, 0, obj);
    const auto exported = ObjIO::loadObj(obj);
    const auto& part = exported.parts.back();
    assert(part.count == tessellateNurbs(*object.nurbs).size() && part.material.shininess == 56);
    assert(squared(part.material.color - object.material.color) < 1e-10F);
    auto invalid = nlohmann::json::parse(std::ifstream(file));
    auto& surface = invalid.at("decoration").at("objects").back();
    assert(surface.at("kind") == "nurbs");
    const auto reject = [&] {
        std::ofstream(file) << invalid;
        try {
            loadSavedLevel(file);
            assert(false);
        } catch (const std::runtime_error&) {}
    };
    surface.at("weights")[0] = 0;
    reject();
    surface.at("weights")[0] = 1;
    surface.at("control_points").erase(0);
    reject();
}

void checkCamera() {
    auto level = makeBlankLevel();
    assert(level.paint({2, 3}, Brush::Wall));
    const auto& room = level.rooms.front();
    const auto& grid = level.solver.room(0);
    for (bool mirror : {false, true}) {
        OrbitCamera camera(0, 0.2F);
        camera.zoom(100);
        camera.pan(30000, -30000, 768);
        assert(camera.position().y < 0);
        camera.constrain(room, grid, mirror);
        const auto eye = camera.position();
        assert(eye.y >= 0.35F && eye.x > -1 && eye.z < room.height + 2);
        const Vec3 target{mirror ? room.width - 3.0F : 2.0F, 0.2F, 1.5F};
        camera.fit(target, target, 1);
        assert(grid.walls.count({2, 3}) && !grid.walls.count({6, 3}) && std::abs(camera.position().z - 3) < 0.55F);
        assert(camera.position().y < room.wallHeight());
        const auto initial = camera.position();
        camera.constrain(room, grid, !mirror);
        assert(squared(initial - camera.position()) == 0);
        camera.constrain(room, grid, mirror);
        assert(camera.position().y > room.wallHeight() + 0.15F);
        camera.fit({4, -2, 1.5F}, {4, -2, 1.5F}, 1);
        camera.constrain(room, grid, mirror);
        assert(std::abs(camera.position().y - 0.35F) < 1e-6F);
    }
}

}

int main() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir = fs::temp_directory_path() / ("parabrick-nurbs-" + std::to_string(stamp));
    assert(fs::create_directory(dir));
    checkSurface();
    checkCamera();
    checkWorkshop(dir);
    fs::remove_all(dir);
    std::cout << "Verified rational basis, normals, workshop transforms, JSON/OBJ and camera constraints\n";
}
