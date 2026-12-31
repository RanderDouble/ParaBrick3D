#include "scene/Workshop.hpp"
#include "scene/Animation.hpp"

#include <algorithm>
#include <cmath>

namespace parabrick {
namespace {

std::size_t cycle(std::size_t index, int delta, std::size_t count) {
    return (index + (delta < 0 ? count - 1 : 1)) % count;
}

template<std::size_t N>
void changeColor(Vec3& color, const std::array<Palette, N>& palette, int delta) {
    const auto index = colorIndex(palette, color);
    color = palette[index == N ? 0 : cycle(index, delta, N)].color;
}

}

Entity workshopObject(std::size_t index, Vec3 base) {
    const auto kind = objectKinds.at(index);
    Vec3 size{0.78F, 0.78F, 0.78F};
    if (kind == MeshKind::Door) size = {1, doorHeight, 0.3F};
    if (kind == MeshKind::Window) size = {0.96F, 0.8F, 0.16F};
    if (kind == MeshKind::Wall) size = {1, 0.85F, 0.42F};
    if (kind == MeshKind::Nurbs) size = {1.25F, 1, 1.25F};
    base.y += size.y * 0.5F;
    Entity object{{base, size}, {finishes[index % finishes.size()].color, 48}, kind};
    if (kind == MeshKind::Nurbs) object.nurbs = std::make_shared<NurbsSurface>();
    return object;
}

namespace {

std::size_t showcase(Room& room) {
    const float center = (room.width - 1) * 0.5F;
    auto& objects = room.decorations;
    std::size_t first = 0;
    for (std::size_t i = 0; i < 6; ++i) {
        const auto kind = objectKinds[i];
        const auto found = std::find_if(objects.begin(), objects.end(), [kind](const Entity& e) {
            return e.exhibit && e.mesh == kind;
        });
        if (i == 0) first = static_cast<std::size_t>(found - objects.begin());
        if (found != objects.end()) continue;
        const Vec3 base{center + (i - 2.5F) * 1.08F, -0.10F, room.height + 0.36F};
        auto piece = workshopObject(i, base);
        piece.exhibit = true;
        objects.push_back(piece);
    }
    return first;
}

void transform(Entity& entity, TransformMode mode, Vec3 delta, std::size_t point) {
    auto& target = entity.transform;
    constexpr float angle = 0.261799388F;
    constexpr float turn = 6.283185307F;
    switch (mode) {
        case TransformMode::Move:
            target.position = target.position + delta * 0.1F;
            break;
        case TransformMode::Rotate:
            target.pitch = std::remainder(target.pitch + delta.z * angle, turn);
            target.yaw = std::remainder(target.yaw + delta.y * angle, turn);
            target.roll = std::remainder(target.roll - delta.x * angle, turn);
            break;
        case TransformMode::Scale:
            target.scale.x = std::max(0.15F, target.scale.x + delta.x * 0.1F);
            target.scale.y = std::max(0.15F, target.scale.y + delta.y * 0.1F);
            target.scale.z = std::max(0.15F, target.scale.z + delta.z * 0.1F);
            break;
        case TransformMode::ControlPoint: {
            // 法线矩阵的转置就是线性部分的逆，保持拉动方向和步长与世界坐标一致。
            const auto inverse = target.matrix().normalMatrix();
            const auto local = [&](int i) {
                return dot({inverse[i], inverse[i + 1], inverse[i + 2]}, delta);
            };
            auto surface = std::make_shared<NurbsSurface>(*entity.nurbs);
            auto& p = surface->controlPoints[point];
            p = p + Vec3{local(0), local(3), local(6)} * 0.1F;
            entity.nurbs = std::move(surface);
            break;
        }
        case TransformMode::Weight: {
            auto surface = std::make_shared<NurbsSurface>(*entity.nurbs);
            auto& weight = surface->weights[point];
            weight = std::clamp(weight + 0.2F * delta.y, NurbsSurface::minWeight, NurbsSurface::maxWeight);
            entity.nurbs = std::move(surface);
            break;
        }
    }
}

void adjustLight(Light& light, LightMode mode, Vec3 delta) {
    if (mode == LightMode::PointPosition) {
        light.vector = light.vector + delta * 0.25F;
    } else if (mode == LightMode::SunDirection) {
        light.vector = light.vector + delta * 0.1F;
        light.vector.y = std::max(0.1F, light.vector.y);
    } else {
        if (delta.x) changeColor(light.color, lightColors, delta.x);
        light.intensity = std::clamp(light.intensity + (delta.y - delta.z) * 0.1F, 0.0F, 5.0F);
    }
}

}

const Entity* Workshop::selected(const Room& room) const {
    return selection < room.decorations.size() ? &room.decorations[selection] : nullptr;
}

void Workshop::select(const Room& room, std::size_t index) {
    selection = index;
    controlPoint = 5;
    const auto* object = selected(room);
    if (!object || object->mesh != MeshKind::Nurbs) transformMode = TransformMode::Move;
}

void Workshop::enterRoom(const Level& level) {
    const int id = level.solver.spot(parabox::PushSolver::playerId).room;
    const auto& room = level.rooms.at(id);
    select(room, 0);
    cursor = {room.width / 2, room.height / 2};
}

Vec3 Workshop::cursorPosition(const Level& level) const {
    const auto& solver = level.solver;
    const auto id = solver.spot(parabox::PushSolver::playerId).room;
    Vec3 base{static_cast<float>(cursor.x), 0.03F, static_cast<float>(cursor.y)};
    if (solver.room(id).walls.count(cursor)) base.y += level.rooms[id].wallHeight(cursor.y);
    for (const auto& entity : solver.entities()) {
        if (entity.spot.room == id && entity.spot.cell == cursor) base.y += 1;
    }
    return base;
}

EditResult Workshop::edit(Level& level, Action action, float yaw) {
    const auto player = level.solver.spot(parabox::PushSolver::playerId);
    auto& room = level.rooms.at(player.room);
    auto& objects = room.decorations;
    switch (action) {
        case Action::LevelTool: tool = Tool::Level; return EditResult::None;
        case Action::ModelTool: tool = Tool::Model; return EditResult::None;
        case Action::TransformTool: tool = Tool::Transform; return EditResult::None;
        case Action::MaterialTool: tool = Tool::Material; return EditResult::None;
        case Action::LightTool: tool = Tool::Light; return EditResult::None;
        case Action::FileTool: tool = Tool::File; return EditResult::None;
        case Action::LeftShoulder:
        case Action::RightShoulder: {
            const int step = action == Action::LeftShoulder ? -1 : 1;
            tool = static_cast<Tool>(cycle(static_cast<std::size_t>(tool), step, static_cast<std::size_t>(Tool::File) + 1));
            return EditResult::None;
        }
        case Action::Start:
        case Action::Showcase:
            if (tool == Tool::Level) return EditResult::NewLevel;
            if (tool == Tool::Model && (action == Action::Showcase || objects.empty())) {
                select(room, showcase(room));
                return EditResult::Showcase;
            }
            if (action == Action::Showcase) return EditResult::None;
            if (tool == Tool::Light) return EditResult::ResetCamera;
            [[fallthrough]];
        case Action::NextObject:
            if (tool == Tool::Transform && transformMode == TransformMode::ControlPoint) {
                controlPoint = cycle(controlPoint, 1, 16);
                return EditResult::None;
            }
            if (tool != Tool::Level && tool != Tool::Light && tool != Tool::File && !objects.empty()) {
                select(room, cycle(selection, 1, objects.size()));
            }
            return EditResult::None;
        case Action::ButtonX:
        case Action::NextItem:
            switch (tool) {
                case Tool::Level:
                    brush = static_cast<Brush>(cycle(static_cast<std::size_t>(brush), 1, brushNames.size()));
                    break;
                case Tool::Model: item = cycle(item, 1, objectKinds.size()); break;
                case Tool::Transform: {
                    const auto* object = selected(room);
                    const auto count = object && object->mesh == MeshKind::Nurbs ? 5 : 3;
                    transformMode = static_cast<TransformMode>(cycle(static_cast<std::size_t>(transformMode), 1, count));
                    break;
                }
                case Tool::Material:
                    if (selected(room)) {
                        auto& texture = objects[selection].material.texture;
                        const auto next = cycle(static_cast<std::size_t>(texture), 1, textureNames.size());
                        texture = static_cast<TextureKind>(next);
                    }
                    break;
                case Tool::Light:
                    lightMode = static_cast<LightMode>(cycle(static_cast<std::size_t>(lightMode), 1, 4));
                    break;
                case Tool::File:
                    fileAction = static_cast<FileAction>(cycle(static_cast<std::size_t>(fileAction), 1, fileActions.size()));
                    break;
            }
            return EditResult::None;
        default: break;
    }

    const int horizontal = (action == Action::Right) - (action == Action::Left);
    const int vertical = (action == Action::Down) - (action == Action::Up);
    if (tool == Tool::File) {
        if (vertical) {
            fileAction = static_cast<FileAction>(cycle(static_cast<std::size_t>(fileAction), vertical, fileActions.size()));
        }
        return action == Action::Confirm || action == Action::ButtonA ? EditResult::ExecuteFile : EditResult::None;
    }
    if (tool == Tool::Level && brush == Brush::Size) {
        if (!level.resizeRoom(horizontal, vertical)) return EditResult::None;
        cursor.x = std::clamp(cursor.x, 0, room.width - 1);
        cursor.y = std::clamp(cursor.y, 0, room.height - 1);
        return EditResult::GridChanged;
    }
    const auto direction = roomDirection(screenToGridDirection({horizontal, vertical}, yaw), player.flip);
    if (tool == Tool::Level || tool == Tool::Model) {
        cursor.x = std::clamp(cursor.x + direction.x, 0, room.width - 1);
        cursor.y = std::clamp(cursor.y + direction.y, 0, room.height - 1);
        const bool place = action == Action::Confirm || action == Action::ButtonA;
        const bool erase = action == Action::Undo || action == Action::ButtonB;
        if (tool == Tool::Level) {
            if ((place || erase) && level.paint(cursor, erase ? Brush::Floor : brush)) {
                return EditResult::GridChanged;
            }
        } else if (place) {
            objects.push_back(workshopObject(item, cursorPosition(level)));
            select(room, objects.size() - 1);
        } else if (erase && selected(room)) {
            objects.erase(objects.begin() + selection);
            select(room, selection && selection == objects.size() ? selection - 1 : selection);
        }
        return EditResult::None;
    }

    if (tool == Tool::Light && lightPower() && (action == Action::Lower || action == Action::Raise)) {
        return EditResult::None;
    }
    const int height = (action == Action::ButtonA || action == Action::Raise)
                     - (action == Action::ButtonB || action == Action::Lower);
    if (!horizontal && !vertical && !height) return EditResult::None;
    auto delta = position(direction);
    delta.y = static_cast<float>(height);
    if (tool == Tool::Light) {
        if (lightPower()) delta = {static_cast<float>(horizontal), delta.y, static_cast<float>(vertical)};
        adjustLight(pointLight() ? room.point : room.directional, lightMode, delta);
    } else if (selected(room)) {
        auto& entity = objects[selection];
        if (tool == Tool::Transform) {
            if (transformMode == TransformMode::Weight && !height) {
                const int row = (static_cast<int>(controlPoint / 4) + vertical + 4) % 4;
                const int col = (static_cast<int>(controlPoint % 4) + horizontal + 4) % 4;
                controlPoint = row * 4 + col;
                return EditResult::None;
            }
            if (transformMode == TransformMode::ControlPoint) {
                delta = Mat4::rotate({0, 1, 0}, yaw).transformPoint({float(horizontal), delta.y, float(vertical)});
                if (player.flip) delta.x = -delta.x;
            } else if (transformMode == TransformMode::Scale) {
                // 视角决定缩放轴，向右、向上始终放大。
                const int amount = horizontal - vertical;
                delta.x = std::abs(direction.x) * amount;
                delta.z = std::abs(direction.y) * amount;
            }
            transform(entity, transformMode, delta, controlPoint);
        } else {
            auto& material = entity.material;
            if (horizontal) changeColor(material.color, finishes, horizontal);
            material.shininess = std::clamp(material.shininess - vertical * 8, 4.0F, 128.0F);
            material.emission = std::clamp(material.emission + height * 0.1F, 0.0F, 2.0F);
        }
    }
    return EditResult::None;
}

}
