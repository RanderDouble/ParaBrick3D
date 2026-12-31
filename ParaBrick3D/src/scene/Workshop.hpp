#pragma once

#include "gameplay/LevelLoader.hpp"
#include "platform/Input.hpp"
#include "scene/Nurbs.hpp"

namespace parabrick {

enum class Tool { Level, Model, Transform, Material, Light, File };
enum class EditResult { None, GridChanged, Showcase, NewLevel, ResetCamera, ExecuteFile };
enum class FileAction { SaveLevel, LoadLevel, ExportObj, ImportObj, Screenshot, Replay };
inline constexpr std::array fileActions{"保存关卡", "读取关卡", "导出模型", "导入模型", "保存截屏", "步数回放"};
static_assert(fileActions.size() == static_cast<std::size_t>(FileAction::Replay) + 1);
enum class TransformMode { Move, Rotate, Scale, ControlPoint, Weight };
enum class LightMode { PointPosition, PointPower, SunDirection, SunPower };

inline constexpr std::array textureNames{"纯色", "石材", "地砖", "木纹", "金属"};
static_assert(textureNames.size() == static_cast<std::size_t>(TextureKind::BrushedMetal) + 1);
inline constexpr std::array brushNames{"石墙", "空地", "木箱", "玩家", "箱目标", "人目标", "嵌套箱", "尺寸"};
static_assert(brushNames.size() == static_cast<std::size_t>(Brush::Size) + 1);

inline constexpr std::array objectKinds{
    MeshKind::Cube, MeshKind::Sphere, MeshKind::Cylinder, MeshKind::Cone, MeshKind::Prism,
    MeshKind::Frustum, MeshKind::Door, MeshKind::Window, MeshKind::Wall, MeshKind::Nurbs
};

Entity workshopObject(std::size_t index, Vec3 base);

struct Palette {
    std::string_view name;
    Vec3 color;
};

inline constexpr std::array<Palette, 6> finishes{{
    {"珊瑚红", {0.91F, 0.075F, 0.055F}}, {"湖水蓝", {0.025F, 0.36F, 0.97F}},
    {"琥珀金", {0.97F, 0.45F, 0.04F}}, {"薄荷绿", {0.02F, 0.75F, 0.39F}},
    {"紫罗兰", {0.44F, 0.15F, 0.96F}}, {"玫瑰粉", {0.94F, 0.14F, 0.44F}}
}};
inline constexpr std::array<Palette, 4> lightColors{{
    {"暖白", {1.0F, 0.94F, 0.87F}}, {"冷青", {0.52F, 0.8F, 1.0F}},
    {"日落橙", {1.0F, 0.34F, 0.10F}}, {"柔紫", {0.68F, 0.44F, 1.0F}}
}};

template<std::size_t N>
std::size_t colorIndex(const std::array<Palette, N>& palette, Vec3 color) {
    for (std::size_t i = 0; i < N; ++i) {
        const auto difference = palette[i].color - color;
        if (dot(difference, difference) < 1e-8F) return i;
    }
    return N;
}

struct Workshop {
    bool active{};
    Tool tool{Tool::Level};
    Brush brush{Brush::Wall};
    std::size_t item{};
    TransformMode transformMode{};
    LightMode lightMode{};
    FileAction fileAction{};
    std::size_t selection{};
    std::size_t controlPoint{5};
    parabox::Vec cursor{};

    void enterRoom(const Level& level);
    void select(const Room& room, std::size_t index);
    bool editingSurface() const {
        return tool == Tool::Transform
            && (transformMode == TransformMode::ControlPoint || transformMode == TransformMode::Weight);
    }
    EditResult edit(Level& level, Action action, float yaw = 0);
    std::size_t previewCount() const {
        if (!active) return 0;
        if (tool == Tool::Level) return brushNames.size();
        return tool == Tool::Model ? objectKinds.size() : 0;
    }
    std::size_t previewIndex() const {
        return tool == Tool::Level ? static_cast<std::size_t>(brush) : item;
    }
    Vec3 cursorPosition(const Level& level) const;
    const Entity* selected(const Room& room) const;
    bool pointLight() const {
        return lightMode == LightMode::PointPosition || lightMode == LightMode::PointPower;
    }
    bool lightPower() const {
        return lightMode == LightMode::PointPower || lightMode == LightMode::SunPower;
    }
};

}
