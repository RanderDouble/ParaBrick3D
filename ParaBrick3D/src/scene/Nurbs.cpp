#include "scene/Nurbs.hpp"

#include <algorithm>

namespace parabrick {
namespace {

struct Basis {
    float value[6]{};
    float derivative[4]{};

    explicit Basis(float t) {
        constexpr float knots[]{0, 0, 0, 0.5F, 1, 1, 1};
        t = std::clamp(t, 0.0F, 1.0F);
        // 末段包含右端点。Cox-de Boor 递推时，重节点的零跨度项取零。
        value[t < knots[3] ? 2 : 3] = 1;
        for (int degree = 1; degree <= 2; ++degree) {
            for (int i = 0; i < 6 - degree; ++i) {
                const float left = knots[i + degree] - knots[i];
                const float right = knots[i + degree + 1] - knots[i + 1];
                const float a = left ? value[i] / left : 0;
                const float b = right ? value[i + 1] / right : 0;
                value[i] = (t - knots[i]) * a + (knots[i + degree + 1] - t) * b;
                if (degree == 2) derivative[i] = 2 * (a - b);
            }
        }
    }
};

}

NurbsSurface::NurbsSurface() {
    weights.fill(1);
    constexpr float heights[]{-0.18F, 0.38F, 0.38F, -0.18F};
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            controlPoints[row * 4 + col] = {col / 3.0F - 0.5F, heights[col] - 0.45F * heights[row],
                                            row / 3.0F - 0.5F};
        }
    }
}

Vertex NurbsSurface::evaluate(float u, float v) const {
    const Basis x(u), y(v);
    Vec3 point{}, du{}, dv{};
    float weight = 0, wu = 0, wv = 0;
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            const int i = row * 4 + col;
            const float w = weights[i];
            const float b = w * x.value[col] * y.value[row];
            const float bu = w * x.derivative[col] * y.value[row];
            const float bv = w * x.value[col] * y.derivative[row];
            point = point + controlPoints[i] * b;
            du = du + controlPoints[i] * bu;
            dv = dv + controlPoints[i] * bv;
            weight += b;
            wu += bu;
            wv += bv;
        }
    }
    point = point * (1 / weight);
    // 两条切线共享正分母，归一化前可约去。控制点重合时保留默认朝向。
    const Vec3 normal = cross(dv - point * wv, du - point * wu);
    return {point, dot(normal, normal) > 1e-16F ? normalized(normal) : Vec3{0, 1, 0}};
}

std::vector<Vertex> tessellateNurbs(const NurbsSurface& surface) {
    constexpr int steps = 12;
    Vertex grid[steps + 1][steps + 1];
    for (int row = 0; row <= steps; ++row) {
        for (int col = 0; col <= steps; ++col) {
            grid[row][col] = surface.evaluate(float(col) / steps, float(row) / steps);
        }
    }
    std::vector<Vertex> vertices;
    vertices.reserve(steps * steps * 12);
    for (int row = 0; row < steps; ++row) {
        for (int col = 0; col < steps; ++col) {
            const auto a = grid[row][col], b = grid[row + 1][col];
            const auto c = grid[row + 1][col + 1], d = grid[row][col + 1];
            vertices.insert(vertices.end(), {a, b, c, a, c, d});
            for (const auto& v : {d, c, a, c, b, a}) vertices.push_back({v.position, v.normal * -1});
        }
    }
    return vertices;
}

}
