#pragma once

#include "math/Math.hpp"

#include <memory>
#include <string>
#include <vector>

namespace parabrick {

struct Transform {
    Vec3 position{};
    Vec3 scale{1, 1, 1};
    float yaw{};
    float pitch{};
    float roll{};

    Mat4 matrix() const {
        auto model = Mat4::translate(position);
        if (yaw) model = model * Mat4::rotate({0, 1, 0}, yaw);
        if (pitch) model = model * Mat4::rotate({1, 0, 0}, pitch);
        if (roll) model = model * Mat4::rotate({0, 0, 1}, roll);
        return model * Mat4::scale(scale);
    }
};

enum class TextureKind { None, Stone, Tile, WoodCrate, BrushedMetal };

struct Material {
    Vec3 color{1, 1, 1};
    float shininess{32.0F};
    float emission{};
    TextureKind texture{TextureKind::None};
};

struct Light {
    Vec3 vector{};
    Vec3 color{1, 1, 1};
    float intensity{1.0F};
};

enum class MeshKind { Floor, Cube, Sphere, Cylinder, Cone, Prism, Frustum, Door, Window, Wall, CustomObj, Nurbs };
inline constexpr float doorHeight = 1.32F;

struct ObjMesh;
struct NurbsSurface;

struct Entity {
    Transform transform;
    Material material;
    MeshKind mesh{MeshKind::Cube};
    bool exhibit{};
    std::string customMesh{};
    std::shared_ptr<const ObjMesh> geometry{};
    std::shared_ptr<NurbsSurface> nurbs{};
};

struct Room {
    int width;
    int height;
    std::string name;
    std::string displayName;
    Vec3 hsv;
    Light directional;
    Light point;
    std::vector<Entity> decorations{};

    static constexpr float wallHeight(int = 0) { return 3.0F; }
};

}
