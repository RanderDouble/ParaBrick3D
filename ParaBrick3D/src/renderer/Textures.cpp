#include "renderer/Textures.hpp"

#include <algorithm>
#include <stdexcept>

namespace parabrick {
namespace {

constexpr int size = TextureMaps::size;

float smooth(float t) {
    t = std::clamp(t, 0.0F, 1.0F);
    return t * t * (3 - 2 * t);
}

// 周期网格上的值噪声，横纵密度可分别控制石纹和拉丝的走向。
float noise(float u, float v, int columns, int rows) {
    const auto sample = [=](int x, int y) {
        std::uint32_t hash = (x % columns) * 0x9e3779b9U + (y % rows) * 0x85ebca6bU;
        hash ^= hash >> 16;
        hash *= 0x7feb352dU;
        hash ^= hash >> 15;
        hash *= 0x846ca68bU;
        hash ^= hash >> 16;
        return static_cast<float>(hash & 65535) / 32767.5F - 1;
    };
    const float x = u * columns, y = v * rows;
    const int i = static_cast<int>(x), j = static_cast<int>(y);
    const float tx = smooth(x - i), ty = smooth(y - j);
    const auto row = [&](int r) { return sample(i, r) * (1 - tx) + sample(i + 1, r) * tx; };
    return row(j) * (1 - ty) + row(j + 1) * ty;
}

struct Texel {
    Vec3 color;
    float height;
};

Texel surface(TextureKind kind, float u, float v) {
    const float dx = std::min(u, 1 - u), dy = std::min(v, 1 - v);
    const float edge = std::min(dx, dy) * size;
    const float grain = noise(u, v, size, size);
    const float cloud = noise(u, v, 5, 5);
    const auto gray = [](float light, float height) -> Texel {
        return {{light, light, light}, height};
    };
    switch (kind) {
        case TextureKind::Stone: {
            const float bevel = smooth((edge - 0.7F) / 6);
            const float stone = 0.08F * cloud + 0.065F * noise(u, v, 21, 21)
                              + 0.12F * noise(u, v, 78, 78) + 0.10F * grain;
            return gray(0.58F + 0.31F * bevel + stone, 2.3F * bevel + 1.5F * stone);
        }
        case TextureKind::Tile: {
            const float bevel = smooth(edge / 5);
            const float streak = noise(u, v, 8, 92);
            return gray(0.68F + 0.23F * bevel + 0.06F * cloud + 0.085F * streak + 0.08F * grain,
                        1.3F * bevel + 0.14F * streak + 0.11F * grain);
        }
        case TextureKind::WoodCrate: {
            const bool frame = edge < 24;
            const float along = frame && dy < dx ? u : v;
            const float across = frame && dy < dx ? v : u;
            const float warp = noise(across, along, 7, 3);
            const float fiber = noise(across + 1 + 0.012F * warp, along, 94, 6);
            const float wood = 0.18F * fiber + 0.12F * warp + 0.06F * grain;
            const float joint = frame ? std::min(edge, 24 - edge)
                                      : std::min(edge - 24, std::abs(u * 4 - std::round(u * 4)) * (size / 4));
            const float bevel = smooth((joint - 0.8F) / 5);
            if (dx * size < 24 && dy * size < 24) {
                const float distance = std::hypot(dx * size - 12, dy * size - 12);
                const float rivet = smooth((7 - distance) / 5);
                return gray(0.33F + 0.22F * bevel + 0.43F * rivet, 2.6F * bevel + 2.2F * rivet);
            }
            const float light = (frame ? 0.95F : 0.81F) + wood + 0.06F * cloud;
            return {Vec3{1, 0.86F, 0.70F} * (light * (0.32F + 0.68F * bevel)),
                    (frame ? 2.4F : 1.4F) * bevel + wood};
        }
        case TextureKind::BrushedMetal: {
            const float line = noise(u, v, 4, size) + 0.6F * noise(u, v, 14, 88);
            return gray(0.86F + 0.12F * line + 0.05F * cloud + 0.045F * grain,
                        0.19F * line + 0.055F * grain);
        }
        default: throw std::invalid_argument("expected a textured material");
    }
}

}

TextureMaps generateTexture(TextureKind kind) {
    TextureMaps maps;
    std::vector<float> heights(size * size);
    maps.albedo.reserve(size * size * 3);
    maps.normal.reserve(size * size * 3);
    const auto write = [](std::vector<std::uint8_t>& rgb, Vec3 value) {
        for (const float channel : {value.x, value.y, value.z}) {
            rgb.push_back(static_cast<std::uint8_t>(std::round(std::clamp(channel, 0.0F, 1.0F) * 255)));
        }
    };
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const auto texel = surface(kind, (x + 0.5F) / size, (y + 0.5F) / size);
            write(maps.albedo, texel.color);
            heights[y * size + x] = texel.height;
        }
    }
    // 在边界跨到相邻重复单元取中心差分，法线与漫反射共用同一条接缝。
    const auto height = [&](int x, int y) {
        return heights[((y + size) % size) * size + (x + size) % size];
    };
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const Vec3 normal = normalized({height(x - 1, y) - height(x + 1, y),
                                            height(x, y - 1) - height(x, y + 1), 2});
            write(maps.normal, normal * 0.5F + Vec3{0.5F, 0.5F, 0.5F});
        }
    }
    return maps;
}

}
