#pragma once

#include "renderer/Primitives.hpp"

namespace parabrick {

struct NurbsSurface {
    static constexpr float minWeight = 0.2F, maxWeight = 5.0F;
    std::array<Vec3, 16> controlPoints;
    std::array<float, 16> weights;

    NurbsSurface();
    Vertex evaluate(float u, float v) const;
};

std::vector<Vertex> tessellateNurbs(const NurbsSurface& surface);

}
