#pragma once

#include "gameplay/PushSolver.hpp"
#include "scene/Nurbs.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace parabrick {

inline parabox::Vec screenToGridDirection(parabox::Vec screenDir, float yaw) {
    if (!screenDir.x && !screenDir.y) return {};
    // 接近 45° 时保留三角函数精度，避免两个屏幕轴同时吸附到 X。
    const double sine = std::sin(static_cast<double>(yaw)), cosine = std::cos(static_cast<double>(yaw));
    const double x = cosine * screenDir.x + sine * screenDir.y;
    const double z = -sine * screenDir.x + cosine * screenDir.y;
    if (std::abs(x) >= std::abs(z)) return {x > 0 ? 1 : -1, 0};
    return {0, z > 0 ? 1 : -1};
}

inline Mat4 previewProjection(int width, int height) {
    const Vec3 center{(width - 1) * 0.5F, 0, (height - 1) * 0.5F};
    const float half = std::max(width, height) * 0.5F;
    return Mat4::ortho(-half, half, -half, half, 0.1F, 6.0F)
         * Mat4::lookAt(center + Vec3{0, 3, 0}, center, {0, 0, -1});
}

struct WallProjection {
    Vec3 ray, eye;
    float perspective;
};

// 逐格越过网格边界，斜穿角落时也检查短于一个采样步长的格子。
inline bool wallOccludesFloor(const parabox::Room& grid, parabox::Vec wall, const WallProjection& projection) {
    const auto interval = [](float distance) {
        return distance == 0 ? std::numeric_limits<float>::infinity() : 1.0F / std::abs(distance);
    };
    const auto hitsFloor = [&](Vec3 offset, Vec3 ray) {
        auto cell = wall;
        const int sx = ray.x > 0 ? 1 : -1;
        const int sz = ray.z > 0 ? 1 : -1;
        const float dx = interval(ray.x), dz = interval(ray.z);
        float nextX = dx * (0.5F - sx * offset.x);
        float nextZ = dz * (0.5F - sz * offset.z);
        while (std::min(nextX, nextZ) <= 1.0F) {
            const float crossing = std::min(nextX, nextZ);
            if (nextX == crossing) {
                cell.x += sx;
                nextX += dx;
            }
            if (nextZ == crossing) {
                cell.y += sz;
                nextZ += dz;
            }
            if (!grid.contains(cell)) break;
            if (!grid.walls.count(cell)) return true;
        }
        return false;
    };
    if (hitsFloor({}, projection.ray)) return true;
    // 透视下，侧面的砖角也可能盖住邻列。将顶面四角投到地板，略微内收以忽略砖缝。
    for (float x : {-0.48F, 0.48F}) {
        for (float z : {-0.48F, 0.48F}) {
            const Vec3 corner{wall.x + x, 0, wall.y + z};
            if (hitsFloor({x, 0, z}, (corner - projection.eye) * projection.perspective)) return true;
        }
    }
    return false;
}

inline Mat4 roomMirror(int width) {
    return Mat4::translate({width - 1.0F, 0, 0}) * Mat4::scale({-1, 1, 1});
}

struct Bounds {
    Vec3 low, high;

    void include(Vec3 p) {
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
    }
};

inline Bounds roomBounds(const Room& room, const Mat4& space) {
    const auto center = space.transformPoint({(room.width - 1) * 0.5F, 0, (room.height - 1) * 0.5F});
    Bounds bounds{center, center};
    const auto includeBox = [&](const Mat4& model, Vec3 low, Vec3 high) {
        for (float x : {low.x, high.x}) {
            for (float y : {low.y, high.y}) {
                for (float z : {low.z, high.z}) bounds.include(model.transformPoint({x, y, z}));
            }
        }
    };
    // 角柱伸出墙格，曲面则始终在正权控制网的凸包内。
    includeBox(space, {-0.72F, -0.42F, -0.72F}, {room.width - 0.28F, room.wallHeight() + 0.02F, room.height - 0.28F});
    for (const auto& entity : room.decorations) {
        const auto model = space * entity.transform.matrix();
        if (entity.mesh == MeshKind::Nurbs) {
            if (!entity.nurbs) throw std::invalid_argument("missing NURBS surface");
            for (const auto p : entity.nurbs->controlPoints) bounds.include(model.transformPoint(p));
        } else {
            includeBox(model, {-0.5F, -0.5F, -0.5F}, {0.5F, 0.5F, 0.5F});
        }
        if (entity.exhibit) {
            const auto p = entity.transform.position;
            includeBox(space, {p.x - 0.49F, -0.26F, p.z - 0.49F}, {p.x + 0.49F, -0.1F, p.z + 0.49F});
        }
    }
    return bounds;
}

class OrbitCamera {
public:
    OrbitCamera() = default;
    OrbitCamera(float yaw, float pitch) : yaw_(yaw), pitch_(pitch) {}

    void orbit(float horizontal, float vertical) {
        yaw_ = std::remainder(yaw_ + horizontal, 6.2831853F);
        pitch_ = std::clamp(pitch_ + vertical, 0.2F, 1.45F);
    }

    void pan(float horizontal, float vertical, int viewportHeight) {
        const Vec3 right = normalized(cross(worldUp, back()));
        const Vec3 up = cross(back(), right);
        const float unitsPerPixel = 2.0F * distance_ * std::tan(fov_ * 0.5F)
                                  / static_cast<float>(viewportHeight);
        target_ = target_ + (right * -horizontal + up * vertical) * unitsPerPixel;
    }

    void zoom(float steps) {
        distance_ = std::clamp(distance_ * std::exp(-steps * 0.12F), 1.5F, 100.0F);
    }

    void constrain(const Room& room, const parabox::Room& grid, bool mirrored) {
        const auto bounds = roomBounds(room, mirrored ? roomMirror(room.width) : Mat4::identity());
        target_.x = std::clamp(target_.x, bounds.low.x, bounds.high.x);
        target_.z = std::clamp(target_.z, bounds.low.z, bounds.high.z);
        const float rise = back().y * distance_;
        target_.y = std::clamp(target_.y, std::max(0.0F, 0.35F - rise), bounds.high.y);
        auto eye = position();
        if (eye.y > room.wallHeight() + 0.15F) return;
        if (mirrored) eye.x = room.width - 1 - eye.x;
        for (const auto cell : grid.walls) {
            if (std::abs(eye.x - cell.x) <= 0.55F && std::abs(eye.z - cell.y) <= 0.55F) {
                target_.y = room.wallHeight() + 0.17F - rise;
                break;
            }
        }
    }

    void fit(Vec3 minimum, Vec3 maximum, float aspect, float coverage = 0.81F) {
        target_ = (minimum + maximum) * 0.5F;
        const Vec3 away = back();
        const Vec3 right = normalized(cross(worldUp, away));
        const Vec3 up = cross(away, right);
        const float verticalLimit = coverage * std::tan(fov_ * 0.5F);
        const float horizontalLimit = verticalLimit * aspect;
        distance_ = 1.5F;
        for (float x : {minimum.x, maximum.x}) {
            for (float y : {minimum.y, maximum.y}) {
                for (float z : {minimum.z, maximum.z}) {
                    const Vec3 offset = Vec3{x, y, z} - target_;
                    const float clearance = std::max(std::abs(dot(offset, right)) / horizontalLimit,
                                                     std::abs(dot(offset, up)) / verticalLimit);
                    distance_ = std::max(distance_, dot(offset, away) + clearance + nearPlane_);
                }
            }
        }
    }

    OrbitCamera scaledDistance(float factor) const {
        OrbitCamera result = *this;
        result.distance_ *= factor;
        return result;
    }

    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    float distance() const { return distance_; }
    Vec3 position() const { return target_ + back() * distance_; }
    WallProjection wallProjection(int width, float height, bool mirrored) const {
        const float reach = height / std::tan(pitch_);
        const float x = -std::sin(yaw_);
        const Vec3 forward{mirrored ? -x : x, 0, -std::cos(yaw_)};
        auto eye = position();
        if (mirrored) eye.x = width - 1 - eye.x;
        return {forward * (reach + 0.5F), eye, height / std::max(eye.y - height, nearPlane_)};
    }
    Mat4 view() const { return Mat4::lookAt(position(), target_, worldUp); }
    Mat4 projection(float aspect) const { return Mat4::perspective(fov_, aspect, nearPlane_, 200.0F); }

private:
    static constexpr Vec3 worldUp{0, 1, 0};
    static constexpr float fov_ = 0.68F;
    static constexpr float nearPlane_ = 0.1F;

    Vec3 target_{};
    float yaw_{0.19F};
    float pitch_{1.0F};
    float distance_{10.0F};

    Vec3 back() const {
        return {std::cos(pitch_) * std::sin(yaw_), std::sin(pitch_),
                std::cos(pitch_) * std::cos(yaw_)};
    }
};

}
