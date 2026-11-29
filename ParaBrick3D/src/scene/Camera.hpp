#pragma once

#include "math/Math.hpp"

#include <algorithm>

namespace parabrick {

class OrbitCamera {
public:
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

    void fit(Vec3 minimum, Vec3 maximum, float aspect) {
        target_ = (minimum + maximum) * 0.5F;
        const Vec3 away = back();
        const Vec3 right = normalized(cross(worldUp, away));
        const Vec3 up = cross(away, right);
        const float verticalLimit = 0.85F * std::tan(fov_ * 0.5F);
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

    Vec3 position() const { return target_ + back() * distance_; }
    Mat4 view() const { return Mat4::lookAt(position(), target_, worldUp); }
    Mat4 projection(float aspect) const { return Mat4::perspective(fov_, aspect, nearPlane_, 200.0F); }

private:
    static constexpr Vec3 worldUp{0, 1, 0};
    static constexpr float fov_ = 0.68F;
    static constexpr float nearPlane_ = 0.1F;

    Vec3 target_{};
    float yaw_{0.28F};
    float pitch_{0.95F};
    float distance_{10.0F};

    Vec3 back() const {
        return {std::cos(pitch_) * std::sin(yaw_), std::sin(pitch_),
                std::cos(pitch_) * std::cos(yaw_)};
    }
};

}
