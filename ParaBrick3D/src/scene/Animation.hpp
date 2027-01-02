#pragma once

#include "gameplay/PushSolver.hpp"
#include "scene/Camera.hpp"

#include <optional>
#include <vector>

namespace parabrick {

inline Vec3 position(parabox::Vec cell) {
    return {static_cast<float>(cell.x), 0, static_cast<float>(cell.y)};
}

inline parabox::Vec roomDirection(parabox::Vec dir, bool flip) {
    return {flip ? -dir.x : dir.x, dir.y};
}

inline float smoothStep(float t) {
    const float x = std::clamp(t, 0.0F, 1.0F);
    return x * x * (3 - 2 * x);
}

struct Pose {
    Vec3 center;
    Vec3 scale{1, 1, 1};
    Mat4 rotation = Mat4::identity();
};

struct Passage {
    static constexpr float duration = 0.20F;
    parabox::Spot from;
    bool entering;
    OrbitCamera previousCamera;
    parabox::Vec dir;
    Mat4 orientation;
    float elapsed{};

    float amount() const { return smoothStep(elapsed / duration); }

    OrbitCamera arrival(const OrbitCamera& camera) const {
        return camera.scaledDistance(1 + (entering ? 0.16F : -0.15F) * (1 - amount()));
    }
};

class Animation {
public:
    static constexpr float rollDuration = 0.12F;
    static constexpr float bumpDuration = 0.16F;
    std::optional<Passage> passage;
    float membranePhase{};

    bool moving() const {
        return passage || std::any_of(motions_.begin(), motions_.end(), [](const auto& motion) {
            return motion.elapsed < motion.duration;
        });
    }

    void advance(float seconds) {
        membranePhase = std::fmod(membranePhase + 2.4F * seconds, 6.283185307F);
        for (auto& motion : motions_) motion.elapsed += seconds;
        if (passage) {
            passage->elapsed += seconds;
            if (passage->elapsed >= Passage::duration) passage.reset();
        }
    }

    Pose pose(int index, parabox::Spot spot) const {
        const auto target = position(spot.cell);
        if (motions_.empty() || motions_[index].elapsed >= motions_[index].duration) {
            if (index == player) return {target + Vec3{0, 0.5F, 0}, {1, 1, 1}, orientation_};
            return {target};
        }

        const auto& motion = motions_[index];
        const float t = motion.elapsed / motion.duration;
        const float eased = smoothStep(t);
        const float pulse = 4 * t * (1 - t);
        if (index == player) {
            if (motion.bump) {
                return roll(target, motion.dir, motion.start.rotation, 0.244346F * smoothStep(pulse));
            }
            if (motion.originRoom >= 0) {
                return roll(target - position(motion.dir) * 0.5F, motion.dir, motion.start.rotation,
                            quarterTurn * eased, 0.2F + 0.8F * eased, 0.5F);
            }
            return roll(motion.start.center, motion.dir, motion.start.rotation, quarterTurn * eased);
        }

        // 推箱时给翻到前方的顶棱留出空间，沿推力方向略微压缩。
        const float slide = motion.originRoom >= 0 ? eased : std::sin(quarterTurn * eased);
        Pose result{motion.start.center + (target - motion.start.center) * slide,
                    motion.start.scale + (Vec3{1, 1, 1} - motion.start.scale) * eased};
        const float along = -0.045F * pulse;
        const float across = 0.03F * pulse;
        result.scale.x += motion.dir.x ? along : across;
        result.scale.z += motion.dir.y ? along : across;
        return result;
    }

    std::optional<Pose> visiblePose(int index, parabox::Spot spot, int room, bool outgoing = false) const {
        if (index == player && outgoing && passage) {
            if (room != passage->from.room) return std::nullopt;
            const float t = passage->amount();
            return roll(position(passage->from.cell), passage->dir, passage->orientation,
                        quarterTurn * t, 1 - 0.8F * t, 0.6F);
        }
        if (index != player && !motions_.empty()) {
            const auto& motion = motions_[index];
            if (motion.originRoom == room && motion.elapsed < 0.10F) {
                const float t = smoothStep(motion.elapsed / 0.10F);
                return Pose{motion.origin.center + position(motion.dir) * (0.6F * t),
                            motion.origin.scale * (1 - 0.8F * t)};
            }
        }
        if (spot.room != room) return std::nullopt;
        return pose(index, spot);
    }

    void animate(const parabox::PushSolver& solver, const std::optional<parabox::Turn>& turn,
                 parabox::Vec dir, const OrbitCamera& camera) {
        if (motions_.empty()) motions_.resize(solver.entities().size());
        if (!turn) {
            motions_[player] = {{position(solver.spot(player).cell), {1, 1, 1}, orientation_},
                                dir, true, bumpDuration};
            return;
        }

        for (const auto& change : *turn) {
            const auto next = change.from.cell + dir;
            const bool mirror = change.from.flip != change.to.flip;
            const bool transfer = change.from.room != change.to.room || mirror || !(next == change.to.cell);
            auto& motion = motions_[change.entity];
            if (change.entity == player) {
                // 连按时上一步已经落到精确的正交姿态，下一步直接绕新底棱起滚。
                const auto inward = roomDirection(dir, mirror);
                Mat4 start = orientation_;
                if (transfer) {
                    const bool entering = solver.room(change.from.room).contains(next);
                    passage = Passage{change.from, entering, camera, dir, start};
                    if (mirror) {
                        const auto flip = Mat4::scale({-1, 1, 1});
                        start = flip * start * flip;
                    }
                }
                motion = {{position(change.from.cell), {1, 1, 1}, start}, inward, false,
                          transfer ? Passage::duration : rollDuration};
                if (transfer) motion.originRoom = change.from.room;
                orientation_ = rotation(inward, quarterTurn) * start;
                for (auto& component : orientation_.values) component = std::round(component);
                continue;
            }

            const Pose start = pose(change.entity, change.from);
            motion = {start, dir, false, rollDuration};
            if (transfer) {
                const auto inward = position(roomDirection(dir, mirror));
                motion.originRoom = change.from.room;
                motion.origin = start;
                motion.start = {position(change.to.cell) - inward * 0.32F, {0.35F, 0.35F, 0.35F}};
                motion.duration = 0.18F;
            }
        }
    }

private:
    static constexpr int player = parabox::PushSolver::playerId;
    static constexpr float quarterTurn = 1.570796327F;
    struct Motion {
        Pose start{};
        parabox::Vec dir{};
        bool bump{};
        float duration{}, elapsed{};
        int originRoom{-1};
        Pose origin{};
    };
    std::vector<Motion> motions_;
    Mat4 orientation_ = Mat4::identity();

    static Mat4 rotation(parabox::Vec dir, float angle) {
        return Mat4::rotate(cross({0, 1, 0}, position(dir)), angle);
    }

    static Pose roll(Vec3 start, parabox::Vec dir, const Mat4& orientation, float angle,
                     float size = 1, float travel = 1) {
        // 单位立方体绕前方底棱旋转，重心相对支点的初始坐标为 (-0.5, 0.5)。
        const float sine = std::sin(angle);
        const float cosine = std::cos(angle);
        const float advance = 0.5F * (1 + sine - cosine);
        Vec3 center = start + position(dir) * (travel * advance);
        center.y = 0.5F * size * (sine + cosine);
        return {center, {size, size, size}, rotation(dir, angle) * orientation};
    }
};

}
