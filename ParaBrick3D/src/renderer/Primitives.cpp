#include "renderer/Primitives.hpp"

#include <cmath>
#include <stdexcept>

namespace parabrick {
namespace {

constexpr float pi = 3.141592654F;
constexpr int segments = 24;
constexpr Vec3 up{0, 1, 0};

Vec3 radial(int index, int sides) {
    const float angle = 2 * pi * (index % sides) / sides;
    return {std::cos(angle), 0, -std::sin(angle)};
}

void quad(std::vector<Vertex>& vertices, Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
    const auto normal = normalized(cross(b - a, c - a));
    for (Vec3 point : {a, b, c, a, c, d}) vertices.push_back({point, normal});
}

void square(std::vector<Vertex>& vertices, float y, float halfWidth, float facing) {
    const float z = halfWidth * facing;
    quad(vertices, {-halfWidth, y, z}, {halfWidth, y, z}, {halfWidth, y, -z}, {-halfWidth, y, -z});
}

void box(std::vector<Vertex>& vertices, float topWidth) {
    square(vertices, -0.5F, 0.5F, -1);
    square(vertices, 0.5F, topWidth * 0.5F, 1);
    constexpr Vec3 corners[]{{-0.5F, 0, 0.5F}, {0.5F, 0, 0.5F}, {0.5F, 0, -0.5F}, {-0.5F, 0, -0.5F}};
    for (int i = 0; i < 4; ++i) {
        const auto a = corners[i], b = corners[(i + 1) % 4];
        quad(vertices, a - up * 0.5F, b - up * 0.5F, b * topWidth + up * 0.5F, a * topWidth + up * 0.5F);
    }
}

void sphere(std::vector<Vertex>& vertices) {
    constexpr int stacks = 16;
    const auto point = [](int i, int j) -> Vertex {
        if (j == 0) return {{0, -0.5F, 0}, {0, -1, 0}};
        if (j == stacks) return {{0, 0.5F, 0}, up};
        const float latitude = pi * (static_cast<float>(j) / stacks - 0.5F);
        const auto normal = radial(i, segments) * std::cos(latitude) + up * std::sin(latitude);
        return {normal * 0.5F, normal};
    };
    vertices.reserve(6 * segments * (stacks - 1));
    for (int j = 0; j < stacks; ++j) {
        for (int i = 0; i < segments; ++i) {
            const Vertex a = point(i, j), c = point(i + 1, j + 1);
            // 两极的每个经度区间只生成一个三角形。
            if (j > 0) vertices.insert(vertices.end(), {a, point(i + 1, j), c});
            if (j + 1 < stacks) vertices.insert(vertices.end(), {a, c, point(i, j + 1)});
        }
    }
}

void column(std::vector<Vertex>& vertices, MeshKind kind) {
    const int sides = kind == MeshKind::Prism ? 6 : segments;
    const Vec3 bottom{0, -0.5F, 0}, top{0, 0.5F, 0}, down{0, -1, 0};
    for (int i = 0; i < sides; ++i) {
        const auto left = radial(i, sides), right = radial(i + 1, sides);
        const auto a = bottom + left * 0.5F, b = bottom + right * 0.5F;
        vertices.insert(vertices.end(), {{bottom, down}, {b, down}, {a, down}});
        if (kind == MeshKind::Cone) {
            const auto slope = [](Vec3 n) { return normalized(n + up * 0.5F); };
            vertices.insert(vertices.end(), {{a, slope(left)}, {b, slope(right)},
                                             {top, slope(normalized(left + right))}});
            continue;
        }
        const auto c = top + right * 0.5F, d = top + left * 0.5F;
        vertices.insert(vertices.end(), {{top, up}, {d, up}, {c, up}});
        if (kind == MeshKind::Prism) {
            quad(vertices, a, b, c, d);
        } else {
            vertices.insert(vertices.end(), {{a, left}, {b, right}, {c, right},
                                             {a, left}, {c, right}, {d, left}});
        }
    }
}

}

std::vector<Vertex> primitiveVertices(MeshKind kind) {
    std::vector<Vertex> vertices;
    switch (kind) {
        case MeshKind::Floor: square(vertices, 0, 0.5F, 1); break;
        case MeshKind::Cube: box(vertices, 1); break;
        case MeshKind::Frustum: box(vertices, 0.56F); break;
        case MeshKind::Sphere: sphere(vertices); break;
        case MeshKind::Cylinder:
        case MeshKind::Cone:
        case MeshKind::Prism: column(vertices, kind); break;
        default: throw std::invalid_argument("expected primitive mesh");
    }
    return vertices;
}

}
