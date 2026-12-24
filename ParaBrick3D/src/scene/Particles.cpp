#include "scene/Particles.hpp"

#include "gameplay/LevelLoader.hpp"

namespace parabrick {
namespace {

constexpr int player = parabox::PushSolver::playerId;

Vec3 theme(const Room& room) {
    return hsvToRgb(room.hsv.x, room.hsv.y, room.hsv.z);
}

Vec3 boxColor(const Level& level, int inside) {
    return inside < 0 ? crateColor : theme(level.rooms[inside]);
}

}

Vec3 hsvToRgb(float h, float s, float v) {
    const float hue = (h - std::floor(h)) * 6;
    const auto channel = [=](float phase) {
        const float k = std::fmod(hue + phase, 6.0F);
        return v * (1 - s * std::clamp(std::min(k, 4 - k), 0.0F, 1.0F));
    };
    return {channel(5), channel(3), channel(1)};
}

float Particles::range(float low, float high) {
    return std::uniform_real_distribution<float>(low, high)(random_);
}

void Particles::clear(bool solved) {
    count_ = 0;
    idleDelay_ = 0;
    victoryProgress_ = solved ? 1 : -1;
}

void Particles::advance(float seconds) {
    idleDelay_ -= seconds;
    if (victoryProgress_ >= 0) victoryProgress_ = std::min(victoryProgress_ + seconds / 0.4F, 1.0F);
    for (std::size_t i = 0; i < count_;) {
        auto& particle = pool_[i];
        particle.remaining -= seconds;
        if (particle.remaining <= 0) {
            particle = pool_[--count_];
            continue;
        }
        particle.position = particle.position + particle.velocity * seconds;
        ++i;
    }
}

void Particles::emit(int room, Vec3 origin, Vec3 velocity, Vec3 color, float size, float lifetime) {
    if (count_ == capacity) return;
    pool_[count_++] = {origin, velocity, color, size, lifetime, lifetime, room};
}

void Particles::emitIdle(const Level& level, const Animation& animation) {
    if (idleDelay_ > 0) return;
    // 每个发射点约 0.31 秒补一颗，初次错开两颗的消逝时间。
    constexpr float interval = 0.31F;
    idleDelay_ = interval;
    const bool initial = count_ == 0;
    const auto& entities = level.solver.entities();
    const int room = entities[player].spot.room;
    for (int i = 0; i < static_cast<int>(entities.size()); ++i) {
        const auto& entity = entities[i];
        if (entity.spot.room != room || (i != player && entity.inside < 0)) continue;
        const auto center = animation.pose(i, entity.spot).center;
        const auto color = i == player ? playerColor : boxColor(level, entity.inside);
        for (int n = initial ? 2 : 1; n > 0 && count_ < capacity; --n) {
            constexpr Vec3 sides[]{{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
            const auto normal = sides[random_() % 4];
            const auto along = cross(normal, {0, 1, 0});
            auto origin = center + normal * range(0.51F, 0.62F) + along * range(-0.45F, 0.45F);
            origin.y += i == player ? range(0.23F, 0.51F) : range(0.74F, 1.01F);
            const auto velocity = normal * range(0.06F, 0.14F) + Vec3{0, range(0.12F, 0.27F), 0};
            emit(room, origin, velocity, color, range(0.05F, 0.09F), range(0.74F, 1.22F));
            if (n == 2) pool_[count_ - 1].remaining -= interval;
        }
    }
}

void Particles::burst(int room, Vec3 edge, Vec3 normal, Vec3 color, int count) {
    const auto tangent = cross(normal, {0, 1, 0});
    for (int i = 0; i < count; ++i) {
        const float side = i % 2 ? 1.0F : -1.0F;
        const auto origin = edge + tangent * (side * range(0.39F, 0.54F));
        const auto velocity = tangent * (side * range(0.36F, 0.92F)) + normal * range(-0.24F, 0.24F)
                            + Vec3{0, range(0.46F, 1.32F), 0};
        emit(room, origin, velocity, color, range(0.04F, 0.075F), range(0.32F, 0.62F));
    }
}

void Particles::celebrate(const Level& level, int room) {
    victoryProgress_ = 0;
    const auto& grid = level.solver.room(room);
    const auto hsv = level.rooms[room].hsv;
    const auto color = hsvToRgb(hsv.x, hsv.y * 0.75F, 1);
    int goals = static_cast<int>(grid.playerGoals.size() + grid.boxGoals.size());
    int remaining = 20;
    for (const auto* cells : {&grid.playerGoals, &grid.boxGoals}) {
        for (const auto cell : *cells) {
            const int count = remaining / goals;
            --goals;
            remaining -= count;
            for (int i = 0; i < count; ++i) {
                const auto origin = position(cell) + Vec3{range(-0.4F, 0.4F), 1.03F, range(-0.4F, 0.4F)};
                const Vec3 velocity{range(-0.8F, 0.8F), range(0.6F, 1.8F), range(-0.8F, 0.8F)};
                emit(room, origin, velocity, color, range(0.05F, 0.1F), range(0.7F, 1.2F));
            }
        }
    }
}

void Particles::onMove(const Level& level, parabox::Spot from, parabox::Vec dir,
                       const std::optional<parabox::Turn>& turn) {
    const auto& solver = level.solver;
    const auto& to = solver.spot(player);
    const auto next = from.cell + dir;
    const auto normal = position(dir);
    const auto edge = position(from.cell) + normal * 0.5F;
    if (!turn) {
        auto color = theme(level.rooms[from.room]);
        for (const auto& entity : solver.entities()) {
            if (entity.spot.room == from.room && entity.spot.cell == next) color = boxColor(level, entity.inside);
        }
        burst(from.room, edge + Vec3{0, 0.68F, 0}, normal, color, 6);
        return;
    }

    if (from.room != to.room || from.flip != to.flip || !(next == to.cell)) {
        // 镜像自引用也会换门，抵达方向要在目标房间计算。
        count_ = 0;
        idleDelay_ = 0;
        const auto inward = position(roomDirection(dir, from.flip != to.flip));
        const int child = solver.room(from.room).contains(next) ? to.room : from.room;
        const auto entrance = position(to.cell) - inward * 0.5F + Vec3{0, 0.53F, 0};
        burst(to.room, entrance, inward, theme(level.rooms[child]), 11);
    } else {
        burst(from.room, edge + Vec3{0, 0.05F, 0}, normal, playerColor, 5);
        for (const auto& change : *turn) {
            if (change.entity == player || change.from.room != from.room || !(change.from.cell == next)) continue;
            const auto color = boxColor(level, solver.entities()[change.entity].inside);
            burst(from.room, edge + Vec3{0, 0.68F, 0}, normal, color, 6);
        }
    }
    if (!solver.isWin()) victoryProgress_ = -1;
    else if (victoryProgress_ < 0) celebrate(level, to.room);
}

}
