// vec.h —— UE4 的最小数学类型（与引擎内存布局严格对齐，禁止加虚函数）
#pragma once
#include <cmath>
#include <cstdint>

static constexpr float PI = 3.14159265358979323846f;
static constexpr float DEG2RAD = PI / 180.0f;
static constexpr float RAD2DEG = 180.0f / PI;

struct Vec2 {
    float x = 0.f, y = 0.f;
};

// UE4 FVector：12 字节，float 顺序 X/Y/Z
struct Vec3 {
    float x = 0.f, y = 0.f, z = 0.f;

    Vec3() = default;
    Vec3(float _x, float _y, float _z) : x(_x), y(_y), z(_z) {}

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }

    float Length() const { return std::sqrt(x * x + y * y + z * z); }
    float Dist(const Vec3& o) const { return (*this - o).Length(); }
    // 厘米 -> 米
    float DistM(const Vec3& o) const { return Dist(o) / 100.0f; }
};

// UE4 FRotator：Pitch(上下) / Yaw(左右) / Roll(翻滚)，单位度
struct Rot {
    float pitch = 0.f, yaw = 0.f, roll = 0.f;

    Rot() = default;
    Rot(float p, float y, float r) : pitch(p), yaw(y), roll(r) {}
};

// UE4 FQuat：16 字节，X/Y/Z/W
struct Quat {
    float x = 0.f, y = 0.f, z = 0.f, w = 1.f;

    // FQuat::RotateVector
    Vec3 RotateVector(const Vec3& v) const {
        const float x2 = x + x, y2 = y + y, z2 = z + z;
        const float xx = x * x2, yy = y * y2, zz = z * z2;
        const float xy = x * y2, xz = x * z2, yz = y * z2;
        const float wx = w * x2, wy = w * y2, wz = w * z2;
        return {
            (1.f - (yy + zz)) * v.x + (xy - wz) * v.y + (xz + wy) * v.z,
            (xy + wz) * v.x + (1.f - (xx + zz)) * v.y + (yz - wx) * v.z,
            (xz - wy) * v.x + (yz + wx) * v.y + (1.f - (xx + yy)) * v.z};
    }
};

// UE4 FMatrix：行主序 float[4][4]，64 字节
struct Mat4 {
    float m[4][4];

    Vec3 TransformPosition(const Vec3& v) const {
        const float x = m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z + m[0][3];
        const float y = m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z + m[1][3];
        const float z = m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z + m[2][3];
        return {x, y, z};
    }
};

static inline Rot QuatToRotator(const Quat& q) {
    const float sinp = 2.f * (q.w * q.y - q.z * q.x);
    Rot r;
    if (std::fabs(sinp) >= 1.f)
        r.pitch = std::copysign(90.f, sinp);
    else
        r.pitch = std::asin(sinp) * RAD2DEG;
    r.yaw = std::atan2(2.f * (q.w * q.z + q.x * q.y), 1.f - 2.f * (q.y * q.y + q.z * q.z)) * RAD2DEG;
    r.roll = std::atan2(2.f * (q.w * q.x + q.y * q.z), 1.f - 2.f * (q.x * q.x + q.y * q.y)) * RAD2DEG;
    return r;
}

static inline void RotatorToQuat(const Rot& r, Quat& q) {
    const float hp = r.pitch * DEG2RAD * 0.5f;
    const float hy = r.yaw * DEG2RAD * 0.5f;
    const float hr = r.roll * DEG2RAD * 0.5f;
    const float cp = std::cos(hp), sp = std::sin(hp);
    const float cy = std::cos(hy), sy = std::sin(hy);
    const float cr = std::cos(hr), sr = std::sin(hr);
    q.w = cr * cp * cy + sr * sp * sy;
    q.x = sr * cp * cy - cr * sp * sy;
    q.y = cr * sp * cy + sr * cp * sy;
    q.z = cr * cp * sy - sr * sp * cy;
}

// 绕欧拉角反向旋转（用于世界->相机空间的取逆）
static inline Vec3 RotateByInverse(const Rot& rot, const Vec3& v) {
    Quat q;
    RotatorToQuat(rot, q);
    Quat iq{-q.x, -q.y, -q.z, q.w};
    return iq.RotateVector(v);
}
