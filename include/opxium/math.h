#ifndef OPXIUM_MATH_H
#define OPXIUM_MATH_H

#include <math.h>
#include <stdbool.h>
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
static inline Vec2 vec2_zero(void)                 { return (Vec2){{0, 0}}; }
static inline Vec2 vec2_splat(float v)              { return (Vec2){{v, v}}; }
static inline Vec2 vec2_neg(Vec2 a)                 { return (Vec2){{-a.x, -a.y}}; }
static inline Vec2 vec2_mul(Vec2 a, Vec2 b)         { return (Vec2){{a.x*b.x, a.y*b.y}}; }   // each part on its own
static inline Vec2 vec2_div(Vec2 a, Vec2 b)         { return (Vec2){{a.x/b.x, a.y/b.y}}; }
static inline float vec2_len_sq(Vec2 a)             { return vec2_dot(a, a); }               // no square root: for comparing
static inline float vec2_dist(Vec2 a, Vec2 b)       { return vec2_len(vec2_sub(a, b)); }
static inline float vec2_dist_sq(Vec2 a, Vec2 b)    { return vec2_len_sq(vec2_sub(a, b)); }
static inline Vec2 vec2_lerp(Vec2 a, Vec2 b, float t) { return (Vec2){{a.x + (b.x-a.x)*t, a.y + (b.y-a.y)*t}}; }
static inline Vec2 vec2_min(Vec2 a, Vec2 b)         { return (Vec2){{fminf(a.x,b.x), fminf(a.y,b.y)}}; }
static inline Vec2 vec2_max(Vec2 a, Vec2 b)         { return (Vec2){{fmaxf(a.x,b.x), fmaxf(a.y,b.y)}}; }
static inline Vec2 vec2_abs(Vec2 a)                 { return (Vec2){{fabsf(a.x), fabsf(a.y)}}; }
static inline Vec2 vec2_floor(Vec2 a)               { return (Vec2){{floorf(a.x), floorf(a.y)}}; }
static inline Vec2 vec2_round(Vec2 a)               { return (Vec2){{roundf(a.x), roundf(a.y)}}; }
static inline Vec2 vec2_clamp(Vec2 a, Vec2 lo, Vec2 hi) { return vec2_min(vec2_max(a, lo), hi); }
static inline bool vec2_near(Vec2 a, Vec2 b, float within) { return fabsf(a.x-b.x) <= within && fabsf(a.y-b.y) <= within; }

// Turned a quarter: (x, y) becomes (-y, x). With Y down the screen that is clockwise.
static inline Vec2 vec2_perp(Vec2 a)                { return (Vec2){{-a.y, a.x}}; }
// The 2D cross product: positive if b is clockwise from a on screen (Y down), negative if not
static inline float vec2_cross(Vec2 a, Vec2 b)      { return a.x*b.y - a.y*b.x; }

// Angles are radians. 0 points right (+X); with Y down the screen they grow clockwise.
static inline float vec2_angle(Vec2 a)              { return atan2f(a.y, a.x); }
static inline Vec2 vec2_from_angle(float rad)       { return (Vec2){{cosf(rad), sinf(rad)}}; }
static inline Vec2 vec2_rotate(Vec2 a, float rad) {
    float c = cosf(rad), s = sinf(rad);
    return (Vec2){{a.x*c - a.y*s, a.x*s + a.y*c}};
}
// Turned around a point instead of around (0, 0)
static inline Vec2 vec2_rotate_around(Vec2 a, Vec2 pivot, float rad) {
    return vec2_add(pivot, vec2_rotate(vec2_sub(a, pivot), rad));
}
static inline float vec2_angle_between(Vec2 a, Vec2 b) { return atan2f(vec2_cross(a, b), vec2_dot(a, b)); }

// The way from one point to another, one unit long; (0, 0) if they are the same point
static inline Vec2 vec2_dir(Vec2 from, Vec2 to)     { return vec2_norm(vec2_sub(to, from)); }
// Bounced off a surface whose normal is `normal` (one unit long)
static inline Vec2 vec2_reflect(Vec2 a, Vec2 normal) { return vec2_sub(a, vec2_scale(normal, 2.0f * vec2_dot(a, normal))); }
// The part of a that lies along b
static inline Vec2 vec2_project(Vec2 a, Vec2 b) {
    float d = vec2_dot(b, b);
    return d > 1e-12f ? vec2_scale(b, vec2_dot(a, b) / d) : vec2_zero();
}
static inline Vec2 vec2_with_len(Vec2 a, float len) { return vec2_scale(vec2_norm(a), len); }
// Shortened to `most` if it is longer; for a speed limit
static inline Vec2 vec2_clamp_len(Vec2 a, float most) {
    float l = vec2_len(a);
    return l > most && l > 1e-7f ? vec2_scale(a, most / l) : a;
}
// A step of at most `maxDistance` from `current` towards `target`, without going past it
static inline Vec2 vec2_move_towards(Vec2 current, Vec2 target, float maxDistance) {
    Vec2 d = vec2_sub(target, current);
    float l = vec2_len(d);
    return l <= maxDistance || l < 1e-7f ? target : vec2_add(current, vec2_scale(d, maxDistance / l));
}
// Eases towards `target` the same way at any frame rate. `speed` is how quickly (try 10).
static inline Vec2 vec2_damp(Vec2 current, Vec2 target, float speed, float dt) {
    return vec2_lerp(current, target, 1.0f - expf(-speed * dt));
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
static inline Vec3 vec3_mul(Vec3 a, Vec3 b)         { return (Vec3){{a.x*b.x, a.y*b.y, a.z*b.z}}; }
static inline float vec3_len_sq(Vec3 a)             { return vec3_dot(a, a); }
static inline float vec3_dist(Vec3 a, Vec3 b)       { return vec3_len(vec3_sub(a, b)); }
static inline Vec3 vec3_min(Vec3 a, Vec3 b)         { return (Vec3){{fminf(a.x,b.x), fminf(a.y,b.y), fminf(a.z,b.z)}}; }
static inline Vec3 vec3_max(Vec3 a, Vec3 b)         { return (Vec3){{fmaxf(a.x,b.x), fmaxf(a.y,b.y), fmaxf(a.z,b.z)}}; }
static inline Vec3 vec3_reflect(Vec3 a, Vec3 normal) { return vec3_sub(a, vec3_scale(normal, 2.0f * vec3_dot(a, normal))); }
static inline Vec3 vec3_project(Vec3 a, Vec3 b) {
    float d = vec3_dot(b, b);
    return d > 1e-12f ? vec3_scale(b, vec3_dot(a, b) / d) : vec3_zero();
}
static inline Vec3 vec3_move_towards(Vec3 current, Vec3 target, float maxDistance) {
    Vec3 d = vec3_sub(target, current);
    float l = vec3_len(d);
    return l <= maxDistance || l < 1e-7f ? target : vec3_add(current, vec3_scale(d, maxDistance / l));
}
static inline Vec2 vec3_xy(Vec3 a)                  { return (Vec2){{a.x, a.y}}; }
static inline Vec3 vec3_from_vec2(Vec2 a, float z)  { return (Vec3){{a.x, a.y, z}}; }

// ── Vec4 ─────────────────────────────────────────────────────────────────────

static inline Vec4 vec4(float x, float y, float z, float w) { return (Vec4){{x,y,z,w}}; }
static inline Vec4 vec4_from_vec3(Vec3 v, float w)          { return (Vec4){{v.x,v.y,v.z,w}}; }
static inline Vec4 vec4_lerp(Vec4 a, Vec4 b, float t) {
    return (Vec4){{a.x+(b.x-a.x)*t, a.y+(b.y-a.y)*t, a.z+(b.z-a.z)*t, a.w+(b.w-a.w)*t}};
}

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
static inline Quat quat_conjugate(Quat q)           { return (Quat){{-q.x, -q.y, -q.z, q.w}}; }
static inline Quat quat_norm(Quat q) {
    float l = sqrtf(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w);
    return l > 1e-7f ? (Quat){{q.x/l, q.y/l, q.z/l, q.w/l}} : quat_identity();
}
// The turn a part of the way (t from 0 to 1) from a to b, the short way round
static inline Quat quat_slerp(Quat a, Quat b, float t) {
    float d = a.x*b.x + a.y*b.y + a.z*b.z + a.w*b.w;
    if (d < 0.0f) { b = (Quat){{-b.x, -b.y, -b.z, -b.w}}; d = -d; }
    if (d > 0.9995f)
        return quat_norm((Quat){{a.x+(b.x-a.x)*t, a.y+(b.y-a.y)*t, a.z+(b.z-a.z)*t, a.w+(b.w-a.w)*t}});
    float th = acosf(d), s = sinf(th);
    float wa = sinf((1.0f - t) * th) / s, wb = sinf(t * th) / s;
    return (Quat){{a.x*wa + b.x*wb, a.y*wa + b.y*wb, a.z*wa + b.z*wb, a.w*wa + b.w*wb}};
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
// A point moved by the matrix (w = 1)
static inline Vec3 mat4_transform_point(Mat4 m, Vec3 p) {
    return (Vec3){{
        p.x*m.m[0][0] + p.y*m.m[1][0] + p.z*m.m[2][0] + m.m[3][0],
        p.x*m.m[0][1] + p.y*m.m[1][1] + p.z*m.m[2][1] + m.m[3][1],
        p.x*m.m[0][2] + p.y*m.m[1][2] + p.z*m.m[2][2] + m.m[3][2]
    }};
}
static inline Mat4 mat4_rotate_z(float rad) {
    Mat4 m = mat4_identity();
    float c = cosf(rad), s = sinf(rad);
    m.m[0][0] = c; m.m[0][1] = s;
    m.m[1][0] = -s; m.m[1][1] = c;
    return m;
}
// Maps the box left..right, top..bottom, near..far to Vulkan's clip space (Y down)
static inline Mat4 mat4_ortho(float left, float right, float top, float bottom, float zNear, float zFar) {
    Mat4 m = mat4_identity();
    m.m[0][0] = 2.0f / (right - left);
    m.m[1][1] = 2.0f / (bottom - top);
    m.m[2][2] = 1.0f / (zFar - zNear);
    m.m[3][0] = -(right + left) / (right - left);
    m.m[3][1] = -(bottom + top) / (bottom - top);
    m.m[3][2] = -zNear / (zFar - zNear);
    return m;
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
#define OPX_TAU  (2.0f * OPX_PI)
#define OPX_DEG2RAD(d) ((d) * OPX_PI / 180.0f)
#define OPX_RAD2DEG(r) ((r) * 180.0f / OPX_PI)
#define OPX_CLAMP(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#define OPX_MAX(a, b)  ((a) > (b) ? (a) : (b))
#define OPX_MIN(a, b)  ((a) < (b) ? (a) : (b))

static inline float opx_clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float opx_clamp01(float v)                   { return opx_clamp(v, 0.0f, 1.0f); }
static inline float opx_sign(float v)                      { return v > 0.0f ? 1.0f : v < 0.0f ? -1.0f : 0.0f; }
static inline bool  opx_near(float a, float b, float within) { return fabsf(a - b) <= within; }

// a when t is 0, b when t is 1, and in between on a straight line
static inline float opx_lerp(float a, float b, float t)    { return a + (b - a) * t; }
// The other way: how far v is from a to b, 0 at a and 1 at b
static inline float opx_inverse_lerp(float a, float b, float v) { return b != a ? (v - a) / (b - a) : 0.0f; }
// v moved from one range to another: opx_remap(health, 0, 100, 0, barWidth)
static inline float opx_remap(float v, float inLo, float inHi, float outLo, float outHi) {
    return opx_lerp(outLo, outHi, opx_inverse_lerp(inLo, inHi, v));
}
// The same, but never outside outLo..outHi
static inline float opx_remap_clamped(float v, float inLo, float inHi, float outLo, float outHi) {
    return opx_lerp(outLo, outHi, opx_clamp01(opx_inverse_lerp(inLo, inHi, v)));
}

// Goes round and round lo..hi instead of stopping at the ends: opx_wrap(370, 0, 360) is 10
static inline float opx_wrap(float v, float lo, float hi) {
    float range = hi - lo;
    if (range <= 0.0f) return lo;
    float r = fmodf(v - lo, range);
    return (r < 0.0f ? r + range : r) + lo;
}
// Goes from 0 up to `length` and back down again as t grows
static inline float opx_ping_pong(float t, float length) {
    if (length <= 0.0f) return 0.0f;
    float r = opx_wrap(t, 0.0f, length * 2.0f);
    return length - fabsf(r - length);
}
// Rounded to the nearest multiple of `step`: opx_snap(37, 16) is 32
static inline float opx_snap(float v, float step) { return step > 0.0f ? roundf(v / step) * step : v; }
// The remainder that is never negative: opx_mod(-1, 4) is 3, where -1 % 4 is -1
static inline int opx_mod(int a, int b) { int r = a % b; return r < 0 ? r + (b < 0 ? -b : b) : r; }

// A step of at most `maxStep` from current towards target, without going past it. For speeds:
//   speed = opx_approach(speed, wanted, acceleration * dt);
static inline float opx_approach(float current, float target, float maxStep) {
    return current < target ? fminf(current + maxStep, target) : fmaxf(current - maxStep, target);
}
// Eases towards target the same way at any frame rate. `speed` is how quickly (try 10).
static inline float opx_damp(float current, float target, float speed, float dt) {
    return opx_lerp(current, target, 1.0f - expf(-speed * dt));
}

// 0 below e0, 1 above e1, and a smooth S in between
static inline float opx_smoothstep(float e0, float e1, float x) {
    float t = opx_clamp01(opx_inverse_lerp(e0, e1, x));
    return t * t * (3.0f - 2.0f * t);
}
static inline float opx_smootherstep(float e0, float e1, float x) {
    float t = opx_clamp01(opx_inverse_lerp(e0, e1, x));
    return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

// ── Angles (radians) ──────────────────────────────────────────────────────────

// The same angle between -pi and pi
static inline float opx_angle_wrap(float rad) { return opx_wrap(rad, -OPX_PI, OPX_PI); }
// How far to turn from a to face b, the short way round: between -pi and pi
static inline float opx_angle_diff(float a, float b) { return opx_angle_wrap(b - a); }
static inline float opx_angle_lerp(float a, float b, float t) { return a + opx_angle_diff(a, b) * t; }
// Turns at most `maxStep` towards target, the short way round
static inline float opx_angle_approach(float current, float target, float maxStep) {
    float d = opx_angle_diff(current, target);
    return fabsf(d) <= maxStep ? target : current + opx_sign(d) * maxStep;
}

// ── Rectangles ────────────────────────────────────────────────────────────────
// x and y are the top-left corner; w and h the size. Y grows down, as on the screen and the map.

typedef struct { float x, y, w, h; } OPXRect;

static inline OPXRect opx_rect(float x, float y, float w, float h) { return (OPXRect){x, y, w, h}; }
// A rectangle of `size` with its middle at `center`
static inline OPXRect opx_rect_centered(Vec2 center, Vec2 size) {
    return (OPXRect){center.x - size.x * 0.5f, center.y - size.y * 0.5f, size.x, size.y};
}
// From two corners, in any order
static inline OPXRect opx_rect_corners(Vec2 a, Vec2 b) {
    return (OPXRect){fminf(a.x, b.x), fminf(a.y, b.y), fabsf(b.x - a.x), fabsf(b.y - a.y)};
}
static inline Vec2 opx_rect_center(OPXRect r)  { return (Vec2){{r.x + r.w * 0.5f, r.y + r.h * 0.5f}}; }
static inline Vec2 opx_rect_size(OPXRect r)    { return (Vec2){{r.w, r.h}}; }
static inline Vec2 opx_rect_min(OPXRect r)     { return (Vec2){{r.x, r.y}}; }
static inline Vec2 opx_rect_max(OPXRect r)     { return (Vec2){{r.x + r.w, r.y + r.h}}; }

// The point a part of the way across and down: (0, 0) top left, (0.5, 1) the middle of the bottom
static inline Vec2 opx_rect_point(OPXRect r, Vec2 fraction) {
    return (Vec2){{r.x + r.w * fraction.x, r.y + r.h * fraction.y}};
}
// The other way: how far across and down a point is, 0 to 1 inside
static inline Vec2 opx_rect_fraction(OPXRect r, Vec2 p) {
    return (Vec2){{r.w != 0.0f ? (p.x - r.x) / r.w : 0.0f, r.h != 0.0f ? (p.y - r.y) / r.h : 0.0f}};
}
// A point in one rectangle moved to the same place in another: the world onto a minimap, the
// mouse onto a picture
static inline Vec2 opx_rect_map(Vec2 p, OPXRect from, OPXRect to) {
    return opx_rect_point(to, opx_rect_fraction(from, p));
}

static inline bool opx_rect_contains(OPXRect r, Vec2 p) {
    return p.x >= r.x && p.x < r.x + r.w && p.y >= r.y && p.y < r.y + r.h;
}
// Rectangles that only share an edge do not overlap
static inline bool opx_rect_overlaps(OPXRect a, OPXRect b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}
// Where they overlap; w and h are 0 if they do not
static inline OPXRect opx_rect_intersection(OPXRect a, OPXRect b) {
    float x0 = fmaxf(a.x, b.x), y0 = fmaxf(a.y, b.y);
    float x1 = fminf(a.x + a.w, b.x + b.w), y1 = fminf(a.y + a.h, b.y + b.h);
    return (OPXRect){x0, y0, fmaxf(x1 - x0, 0.0f), fmaxf(y1 - y0, 0.0f)};
}
// The smallest rectangle around both
static inline OPXRect opx_rect_union(OPXRect a, OPXRect b) {
    float x0 = fminf(a.x, b.x), y0 = fminf(a.y, b.y);
    float x1 = fmaxf(a.x + a.w, b.x + b.w), y1 = fmaxf(a.y + a.h, b.y + b.h);
    return (OPXRect){x0, y0, x1 - x0, y1 - y0};
}
// Bigger by `amount` on every side; a negative amount makes it smaller
static inline OPXRect opx_rect_grow(OPXRect r, float amount) {
    return (OPXRect){r.x - amount, r.y - amount, r.w + amount * 2.0f, r.h + amount * 2.0f};
}
static inline OPXRect opx_rect_move(OPXRect r, Vec2 by) { return (OPXRect){r.x + by.x, r.y + by.y, r.w, r.h}; }
// The point inside the rectangle that is nearest to p
static inline Vec2 opx_rect_clamp_point(OPXRect r, Vec2 p) {
    return (Vec2){{opx_clamp(p.x, r.x, r.x + r.w), opx_clamp(p.y, r.y, r.y + r.h)}};
}
// The biggest rectangle of the same shape as `size` that fits inside `outer`, in its middle. For
// pictures that must not be stretched: the bars at the sides are what is left over.
static inline OPXRect opx_rect_fit(Vec2 size, OPXRect outer) {
    if (size.x <= 0.0f || size.y <= 0.0f) return (OPXRect){outer.x + outer.w * 0.5f, outer.y + outer.h * 0.5f, 0, 0};
    float k = fminf(outer.w / size.x, outer.h / size.y);
    return opx_rect_centered(opx_rect_center(outer), vec2(size.x * k, size.y * k));
}

// ── Shapes and lines ──────────────────────────────────────────────────────────

// The point on the line from a to b that is nearest to p
static inline Vec2 opx_closest_on_segment(Vec2 p, Vec2 a, Vec2 b) {
    Vec2 ab = vec2_sub(b, a);
    float d = vec2_dot(ab, ab);
    float t = d > 1e-12f ? opx_clamp01(vec2_dot(vec2_sub(p, a), ab) / d) : 0.0f;
    return vec2_add(a, vec2_scale(ab, t));
}

// Do the lines a0-a1 and b0-b1 cross? `at` (may be NULL) is where.
static inline bool opx_segments_cross(Vec2 a0, Vec2 a1, Vec2 b0, Vec2 b1, Vec2* at) {
    Vec2 r = vec2_sub(a1, a0), s = vec2_sub(b1, b0);
    float d = vec2_cross(r, s);
    if (fabsf(d) < 1e-12f) return false;   // parallel
    Vec2 q = vec2_sub(b0, a0);
    float t = vec2_cross(q, s) / d, u = vec2_cross(q, r) / d;
    if (t < 0.0f || t > 1.0f || u < 0.0f || u > 1.0f) return false;
    if (at) *at = vec2_add(a0, vec2_scale(r, t));
    return true;
}

static inline bool opx_point_in_circle(Vec2 p, Vec2 center, float radius) {
    return vec2_dist_sq(p, center) <= radius * radius;
}
static inline bool opx_circle_overlaps_rect(Vec2 center, float radius, OPXRect r) {
    return vec2_dist_sq(center, opx_rect_clamp_point(r, center)) < radius * radius;
}
static inline bool opx_point_in_triangle(Vec2 p, Vec2 a, Vec2 b, Vec2 c) {
    float d1 = vec2_cross(vec2_sub(b, a), vec2_sub(p, a));
    float d2 = vec2_cross(vec2_sub(c, b), vec2_sub(p, b));
    float d3 = vec2_cross(vec2_sub(a, c), vec2_sub(p, c));
    bool neg = d1 < 0 || d2 < 0 || d3 < 0, pos = d1 > 0 || d2 > 0 || d3 > 0;
    return !(neg && pos);
}
// Any polygon, its corners in order, in either direction; it may be concave
static inline bool opx_point_in_polygon(Vec2 p, const Vec2* points, int count) {
    bool inside = false;
    for (int i = 0, j = count - 1; i < count; j = i++) {
        const Vec2 a = points[i], b = points[j];
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) inside = !inside;
    }
    return inside;
}

// ── Placing things on other things (2D transforms) ────────────────────────────
// Where something is, how far it is turned and how big it is. Points on it ("local": the gun at
// the end of an arm, the hand of a clock) are mapped to the world and back with these.
//
//   OPXTransform2D arm = opx_transform2d(shoulder, angle, vec2(1, 1));
//   Vec2 muzzle = opx_transform_point(arm, vec2(24, 0));   // 24 units along the arm

typedef struct {
    Vec2  position;
    float rotation;   // radians, clockwise on screen
    Vec2  scale;
} OPXTransform2D;

static inline OPXTransform2D opx_transform2d(Vec2 position, float rotation, Vec2 scale) {
    return (OPXTransform2D){position, rotation, scale};
}
static inline OPXTransform2D opx_transform2d_identity(void) {
    return (OPXTransform2D){{{0, 0}}, 0.0f, {{1, 1}}};
}
// A point on the thing to the world
static inline Vec2 opx_transform_point(OPXTransform2D t, Vec2 local) {
    return vec2_add(t.position, vec2_rotate(vec2_mul(local, t.scale), t.rotation));
}
// A point in the world to the thing's own
static inline Vec2 opx_transform_inverse_point(OPXTransform2D t, Vec2 world) {
    Vec2 p = vec2_rotate(vec2_sub(world, t.position), -t.rotation);
    return vec2(t.scale.x != 0.0f ? p.x / t.scale.x : 0.0f, t.scale.y != 0.0f ? p.y / t.scale.y : 0.0f);
}
// A direction (no position) on the thing to the world
static inline Vec2 opx_transform_vector(OPXTransform2D t, Vec2 local) {
    return vec2_rotate(vec2_mul(local, t.scale), t.rotation);
}
// Something attached to something else: where a sword held by a hand is in the world. Exact when
// the parent is as wide as it is tall (scale x == y), as nearly everything is.
static inline OPXTransform2D opx_transform_combine(OPXTransform2D parent, OPXTransform2D child) {
    return (OPXTransform2D){opx_transform_point(parent, child.position), parent.rotation + child.rotation,
                            vec2_mul(parent.scale, child.scale)};
}

#endif // OPXIUM_MATH_H
