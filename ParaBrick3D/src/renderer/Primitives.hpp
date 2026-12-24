#pragma once

#include "scene/SceneTypes.hpp"

namespace parabrick {

struct Vertex {
    Vec3 position;
    Vec3 normal;
};

std::vector<Vertex> primitiveVertices(MeshKind kind);

}
