#pragma once

#include "scene/Animation.hpp"

#include <array>
#include <random>

namespace parabrick {

struct Level;

// 实体和粒子共用 sRGB 调色，只有参与光照的材质需要转到线性空间。
Vec3 hsvToRgb(float h, float s, float v);
inline const Vec3 playerColor = hsvToRgb(0.9F, 1, 0.7F);
inline const Vec3 crateColor = hsvToRgb(0.1F, 0.8F, 1);

struct Particle {
    Vec3 position, velocity, color;
    float size, remaining, lifetime;
    int room;
};

class Particles {
public:
    static constexpr std::size_t capacity = 256;

    const Particle* begin() const { return pool_.data(); }
    const Particle* end() const { return begin() + count_; }
    std::size_t size() const { return count_; }
    float victory() const { return smoothStep(victoryProgress_); }

    void clear(bool solved = false);
    void advance(float seconds);
    void emitIdle(const Level& level, const Animation& animation);
    void onMove(const Level& level, parabox::Spot from, parabox::Vec dir,
                const std::optional<parabox::Turn>& turn);

private:
    std::array<Particle, capacity> pool_{};
    std::size_t count_{};
    std::minstd_rand random_;
    float idleDelay_{};
    float victoryProgress_{-1};

    float range(float low, float high);
    void emit(int room, Vec3 origin, Vec3 velocity, Vec3 color, float size, float lifetime);
    void burst(int room, Vec3 edge, Vec3 normal, Vec3 color, int count);
    void celebrate(const Level& level, int room);
};

}
