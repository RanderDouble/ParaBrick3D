#pragma once

#include "math/Math.hpp"

#include <string>

namespace parabrick {

struct Transform {
    Vec3 position{};
    Vec3 scale{1, 1, 1};
    float yaw{};

    Mat4 matrix() const {
        return Mat4::translate(position) * Mat4::rotate({0, 1, 0}, yaw) * Mat4::scale(scale);
    }
};

struct Material {
    Vec3 color{1, 1, 1};
    float shininess{32.0F};
    float emission{};
};

struct Light {
    Vec3 vector{};
    Vec3 color{1, 1, 1};
    float intensity{1.0F};
};

enum class MeshKind { Cube, Floor };

struct Entity {
    Transform transform;
    Material material;
    MeshKind mesh{MeshKind::Cube};
};

struct Room {
    int width;
    int height;
    std::string name;
    Light directional;
    Light point;
};

}
