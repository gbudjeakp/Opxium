#ifndef OPXIUM_MATH_H
#define OPXIUM_MATH_H

#include <math.h>
#include <string.h>

// ── Types ────────────────────────────────────────────────────────────────────

typedef union { struct { float x, y;       }; float v[2]; } Vec2;
typedef union { struct { float x, y, z;    }; float v[3]; } Vec3;
typedef union { struct { float x, y, z, w; }; float v[4]; } Vec4;
typedef union { struct { float x, y, z, w; }; float v[4]; } Quat;
typedef struct { float m[4][4]; } Mat4;

// ── Vec2 ─────────────────────────────────────────────────────────────────────

static inline Vec2 vec2(float x, float y)         { return (Vec2){{x, y}}; }
static inline Vec2 vec2_add(Vec2 a, Vec2 b)        { return (Vec2){{a.x+b.x, a.y+b.y}}; }
static inline Vec2 vec2_sub(Vec2 a, Vec2 b)        { return (Vec2){{a.x-b.x, a.y-b.y}}; }
static inline Vec2 vec2_scale(Vec2 a, float s)     { return (Vec2){{a.x*s, a.y*s}}; }
static inline float vec2_dot(Vec2 a, Vec2 b)       { return a.x*b.x + a.y*b.y; }
static inline float vec2_len(Vec2 a)               { return sqrtf(vec2_dot(a, a)); }
static inline Vec2 vec2_norm(Vec2 a) {
    float l = vec2_len(a);
    return l > 1e-7f ? vec2_scale(a, 1.0f / l) : (Vec2){{0,0}};
}

// ── Vec3 ─────────────────────────────────────────────────────────────────────

static inline Vec3 vec3(float x, float y, float z) { return (Vec3){{x, y, z}}; }
static inline Vec3 vec3_zero(void)                  { return (Vec3){{0,0,0}}; }
static inline Vec3 vec3_add(Vec3 a, Vec3 b)         { return (Vec3){{a.x+b.x, a.y+b.y, a.z+b.z}}; }
static inline Vec3 vec3_sub(Vec3 a, Vec3 b)         { return (Vec3){{a.x-b.x, a.y-b.y, a.z-b.z}}; }
static inline Vec3 vec3_scale(Vec3 a, float s)      { return (Vec3){{a.x*s, a.y*s, a.z*s}}; }
static inline Vec3 vec3_neg(Vec3 a)                 { return (Vec3){{-a.x,-a.y,-a.z}}; }
static inline float vec3_dot(Vec3 a, Vec3 b)        { return a.x*b.x + a.y*b.y + a.z*b.z; }
static inline float vec3_len(Vec3 a)                { return sqrtf(vec3_dot(a, a)); }
static inline Vec3 vec3_norm(Vec3 a) {
    float l = vec3_len(a);
    return l > 1e-7f ? vec3_scale(a, 1.0f / l) : vec3_zero();
}
static inline Vec3 vec3_cross(Vec3 a, Vec3 b) {
    return (Vec3){{
        a.y*b.z - a.z*b.y,
        a.z*b.x - a.x*b.z,
        a.x*b.y - a.y*b.x
    }};
}
static inline Vec3 vec3_lerp(Vec3 a, Vec3 b, float t) {
    return vec3_add(vec3_scale(a, 1.0f-t), vec3_scale(b, t));
}

// ── Vec4 ─────────────────────────────────────────────────────────────────────

static inline Vec4 vec4(float x, float y, float z, float w) { return (Vec4){{x,y,z,w}}; }
static inline Vec4 vec4_from_vec3(Vec3 v, float w)          { return (Vec4){{v.x,v.y,v.z,w}}; }

// ── Quat ─────────────────────────────────────────────────────────────────────

static inline Quat quat_identity(void)              { return (Quat){{0,0,0,1}}; }
static inline Quat quat_axis_angle(Vec3 axis, float rad) {
    float s = sinf(rad * 0.5f);
    return (Quat){{axis.x*s, axis.y*s, axis.z*s, cosf(rad * 0.5f)}};
}
static inline Quat quat_mul(Quat a, Quat b) {
    return (Quat){{
        a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
        a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
        a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
        a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z
    }};
}
static inline Vec3 quat_rotate(Quat q, Vec3 v) {
    Vec3 u = {{q.x, q.y, q.z}};
    float s = q.w;
    return vec3_add(
        vec3_add(vec3_scale(u, 2.0f * vec3_dot(u, v)),
                 vec3_scale(v, s*s - vec3_dot(u,u))),
        vec3_scale(vec3_cross(u, v), 2.0f * s));
}

// ── Mat4 ─────────────────────────────────────────────────────────────────────

static inline Mat4 mat4_identity(void) {
    Mat4 m = {0};
    m.m[0][0] = m.m[1][1] = m.m[2][2] = m.m[3][3] = 1.0f;
    return m;
}
static inline Mat4 mat4_translate(Vec3 t) {
    Mat4 m = mat4_identity();
    m.m[3][0] = t.x; m.m[3][1] = t.y; m.m[3][2] = t.z;
    return m;
}
static inline Mat4 mat4_scale(Vec3 s) {
    Mat4 m = mat4_identity();
    m.m[0][0] = s.x; m.m[1][1] = s.y; m.m[2][2] = s.z;
    return m;
}
static inline Mat4 mat4_from_quat(Quat q) {
    float xx=q.x*q.x, yy=q.y*q.y, zz=q.z*q.z;
    float xy=q.x*q.y, xz=q.x*q.z, yz=q.y*q.z;
    float wx=q.w*q.x, wy=q.w*q.y, wz=q.w*q.z;
    Mat4 m = mat4_identity();
    m.m[0][0]=1-2*(yy+zz); m.m[0][1]=2*(xy+wz);   m.m[0][2]=2*(xz-wy);
    m.m[1][0]=2*(xy-wz);   m.m[1][1]=1-2*(xx+zz); m.m[1][2]=2*(yz+wx);
    m.m[2][0]=2*(xz+wy);   m.m[2][1]=2*(yz-wx);   m.m[2][2]=1-2*(xx+yy);
    return m;
}
static inline Mat4 mat4_mul(Mat4 a, Mat4 b) {
    Mat4 r = {0};
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            for (int k = 0; k < 4; k++)
                r.m[i][j] += a.m[i][k] * b.m[k][j];
    return r;
}
static inline Mat4 mat4_perspective(float fovY, float aspect, float zNear, float zFar) {
    float f = 1.0f / tanf(fovY * 0.5f);
    Mat4 m = {0};
    m.m[0][0] = f / aspect;
    m.m[1][1] = -f; // flip Y for Vulkan
    m.m[2][2] = zFar / (zNear - zFar);
    m.m[2][3] = -1.0f;
    m.m[3][2] = (zNear * zFar) / (zNear - zFar);
    return m;
}
static inline Mat4 mat4_look_at(Vec3 eye, Vec3 center, Vec3 up) {
    Vec3 f = vec3_norm(vec3_sub(center, eye));
    Vec3 r = vec3_norm(vec3_cross(f, up));
    Vec3 u = vec3_cross(r, f);
    Mat4 m = mat4_identity();
    m.m[0][0]=r.x; m.m[1][0]=r.y; m.m[2][0]=r.z;
    m.m[0][1]=u.x; m.m[1][1]=u.y; m.m[2][1]=u.z;
    m.m[0][2]=-f.x;m.m[1][2]=-f.y;m.m[2][2]=-f.z;
    m.m[3][0]=-vec3_dot(r,eye);
    m.m[3][1]=-vec3_dot(u,eye);
    m.m[3][2]= vec3_dot(f,eye);
    return m;
}

// ── Scalar helpers ────────────────────────────────────────────────────────────

#define OPX_PI   3.14159265358979323846f
#define OPX_DEG2RAD(d) ((d) * OPX_PI / 180.0f)
#define OPX_RAD2DEG(r) ((r) * 180.0f / OPX_PI)
#define OPX_CLAMP(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#define OPX_MAX(a, b)  ((a) > (b) ? (a) : (b))
#define OPX_MIN(a, b)  ((a) < (b) ? (a) : (b))

#endif // OPXIUM_MATH_H
