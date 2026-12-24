#pragma once

#include "scene/SceneTypes.hpp"

#include <cstdint>

namespace parabrick {

struct TextureMaps {
    static constexpr int size = 256;
    std::vector<std::uint8_t> albedo, normal;
};

TextureMaps generateTexture(TextureKind kind);

}
