#pragma once

#include <array>
#include <cmath>

namespace parabrick {

struct Vec3 {
    float x{}, y{}, z{};

    Vec3 operator+(Vec3 other) const { return {x + other.x, y + other.y, z + other.z}; }
    Vec3 operator-(Vec3 other) const { return {x - other.x, y - other.y, z - other.z}; }
    Vec3 operator*(float factor) const { return {x * factor, y * factor, z * factor}; }
};

inline float dot(Vec3 left, Vec3 right) {
    return left.x * right.x + left.y * right.y + left.z * right.z;
}

inline Vec3 cross(Vec3 left, Vec3 right) {
    return {left.y * right.z - left.z * right.y, left.z * right.x - left.x * right.z,
            left.x * right.y - left.y * right.x};
}

inline Vec3 normalized(Vec3 value) {
    return value * (1.0F / std::sqrt(dot(value, value)));
}

struct Mat4 {
    std::array<float, 16> values{};

    float& operator()(int row, int column) { return values[column * 4 + row]; }
    float operator()(int row, int column) const { return values[column * 4 + row]; }

    static Mat4 identity() {
        return {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    }

    static Mat4 ortho(float left, float right, float bottom, float top, float nearPlane, float farPlane) {
        Mat4 result = identity();
        result(0, 0) = 2 / (right - left);
        result(1, 1) = 2 / (top - bottom);
        result(2, 2) = -2 / (farPlane - nearPlane);
        result(0, 3) = -(right + left) / (right - left);
        result(1, 3) = -(top + bottom) / (top - bottom);
        result(2, 3) = -(farPlane + nearPlane) / (farPlane - nearPlane);
        return result;
    }

    static Mat4 perspective(float fov, float aspect, float nearPlane, float farPlane) {
        const float focalLength = 1.0F / std::tan(fov * 0.5F);
        Mat4 result;
        result(0, 0) = focalLength / aspect;
        result(1, 1) = focalLength;
        result(2, 2) = (farPlane + nearPlane) / (nearPlane - farPlane);
        result(2, 3) = 2.0F * farPlane * nearPlane / (nearPlane - farPlane);
        result(3, 2) = -1.0F;
        return result;
    }

    static Mat4 lookAt(Vec3 eye, Vec3 target, Vec3 up) {
        const Vec3 back = normalized(eye - target);
        const Vec3 right = normalized(cross(up, back));
        const Vec3 vertical = cross(back, right);
        return {{right.x, vertical.x, back.x, 0,
                 right.y, vertical.y, back.y, 0,
                 right.z, vertical.z, back.z, 0,
                 -dot(right, eye), -dot(vertical, eye), -dot(back, eye), 1}};
    }

    static Mat4 translate(Vec3 position) {
        Mat4 result = identity();
        result(0, 3) = position.x;
        result(1, 3) = position.y;
        result(2, 3) = position.z;
        return result;
    }

    static Mat4 rotate(Vec3 axis, float radians) {
        axis = normalized(axis);
        const float cosine = std::cos(radians);
        const float sine = std::sin(radians);
        const float remainder = 1.0F - cosine;
        const float xy = axis.x * axis.y * remainder;
        const float xz = axis.x * axis.z * remainder;
        const float yz = axis.y * axis.z * remainder;
        return {{cosine + axis.x * axis.x * remainder, xy + axis.z * sine, xz - axis.y * sine, 0,
                 xy - axis.z * sine, cosine + axis.y * axis.y * remainder, yz + axis.x * sine, 0,
                 xz + axis.y * sine, yz - axis.x * sine, cosine + axis.z * axis.z * remainder, 0,
                 0, 0, 0, 1}};
    }

    static Mat4 scale(Vec3 factors) {
        return {{factors.x, 0, 0, 0, 0, factors.y, 0, 0, 0, 0, factors.z, 0, 0, 0, 0, 1}};
    }

    Vec3 transformPoint(Vec3 p) const {
        const auto component = [&](int row) {
            return (*this)(row, 0) * p.x + (*this)(row, 1) * p.y + (*this)(row, 2) * p.z + (*this)(row, 3);
        };
        return {component(0), component(1), component(2)};
    }

    Mat4 transpose() const {
        Mat4 result;
        for (int column = 0; column < 4; ++column) {
            for (int row = 0; row < 4; ++row) result(row, column) = (*this)(column, row);
        }
        return result;
    }

    std::array<float, 9> normalMatrix() const {
        const Vec3 first{(*this)(0, 0), (*this)(1, 0), (*this)(2, 0)};
        const Vec3 second{(*this)(0, 1), (*this)(1, 1), (*this)(2, 1)};
        const Vec3 third{(*this)(0, 2), (*this)(1, 2), (*this)(2, 2)};
        const Vec3 firstCofactor = cross(second, third);
        const float inverseDeterminant = 1.0F / dot(first, firstCofactor);
        const Vec3 firstNormal = firstCofactor * inverseDeterminant;
        const Vec3 secondNormal = cross(third, first) * inverseDeterminant;
        const Vec3 thirdNormal = cross(first, second) * inverseDeterminant;
        return {firstNormal.x, firstNormal.y, firstNormal.z,
                secondNormal.x, secondNormal.y, secondNormal.z,
                thirdNormal.x, thirdNormal.y, thirdNormal.z};
    }

    Mat4 operator*(const Mat4& other) const {
        Mat4 result;
        for (int column = 0; column < 4; ++column) {
            for (int row = 0; row < 4; ++row) {
                for (int index = 0; index < 4; ++index) {
                    result(row, column) += (*this)(row, index) * other(index, column);
                }
            }
        }
        return result;
    }
};

}
