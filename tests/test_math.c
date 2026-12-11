// Unit tests for the math library (vectors, quaternions, matrices)
#include "opxium/math.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static bool near(float a, float b) { return fabsf(a - b) < 1e-4f; }
static bool near3(Vec3 a, Vec3 b) { return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z); }

static void test_vec2(void) {
    Vec2 a = vec2(3, 4), b = vec2(1, -2);
    CHECK(near(vec2_len(a), 5.0f));
    CHECK(near(vec2_dot(a, b), -5.0f));
    Vec2 s = vec2_add(a, b), d = vec2_sub(a, b), k = vec2_scale(a, 2.0f);
    CHECK(near(s.x, 4) && near(s.y, 2));
    CHECK(near(d.x, 2) && near(d.y, 6));
    CHECK(near(k.x, 6) && near(k.y, 8));
    CHECK(near(a.v[0], 3) && near(a.v[1], 4));        // union: x/y alias v[0]/v[1]

    Vec2 n = vec2_norm(a);
    CHECK(near(vec2_len(n), 1.0f) && near(n.x, 0.6f) && near(n.y, 0.8f));
    Vec2 z = vec2_norm(vec2(0, 0));                    // normalising zero must not give NaN
    CHECK(z.x == 0.0f && z.y == 0.0f);
}

static void test_vec3(void) {
    Vec3 x = vec3(1, 0, 0), y = vec3(0, 1, 0), z = vec3(0, 0, 1);
    CHECK(near3(vec3_cross(x, y), z));
    CHECK(near3(vec3_cross(y, x), vec3_neg(z)));       // anticommutative
    CHECK(near(vec3_dot(x, y), 0.0f));
    CHECK(near(vec3_len(vec3(2, 3, 6)), 7.0f));
    CHECK(near3(vec3_add(x, y), vec3(1, 1, 0)));
    CHECK(near3(vec3_sub(x, y), vec3(1, -1, 0)));
    CHECK(near3(vec3_scale(vec3(1, 2, 3), 2), vec3(2, 4, 6)));
    CHECK(near3(vec3_zero(), vec3(0, 0, 0)));

    Vec3 n = vec3_norm(vec3(0, 0, 5));
    CHECK(near3(n, z));
    CHECK(near3(vec3_norm(vec3_zero()), vec3_zero()));

    CHECK(near3(vec3_lerp(vec3(0, 0, 0), vec3(10, 20, 30), 0.0f), vec3(0, 0, 0)));
    CHECK(near3(vec3_lerp(vec3(0, 0, 0), vec3(10, 20, 30), 1.0f), vec3(10, 20, 30)));
    CHECK(near3(vec3_lerp(vec3(0, 0, 0), vec3(10, 20, 30), 0.5f), vec3(5, 10, 15)));

    Vec4 v4 = vec4_from_vec3(vec3(1, 2, 3), 1.0f);
    CHECK(near(v4.x, 1) && near(v4.y, 2) && near(v4.z, 3) && near(v4.w, 1));
}

static void test_quaternions(void) {
    // Turning (1,0,0) a quarter turn about Z gives (0,1,0)
    Quat q = quat_axis_angle(vec3(0, 0, 1), OPX_PI * 0.5f);
    CHECK(near3(quat_rotate(q, vec3(1, 0, 0)), vec3(0, 1, 0)));
    CHECK(near3(quat_rotate(quat_identity(), vec3(1, 2, 3)), vec3(1, 2, 3)));

    // Two quarter turns make a half turn
    Quat half = quat_mul(q, q);
    CHECK(near3(quat_rotate(half, vec3(1, 0, 0)), vec3(-1, 0, 0)));

    // Rotation keeps length
    Quat r = quat_axis_angle(vec3_norm(vec3(1, 1, 0)), 1.234f);
    CHECK(near(vec3_len(quat_rotate(r, vec3(3, 4, 5))), vec3_len(vec3(3, 4, 5))));
}

static void test_matrices(void) {
    Mat4 i = mat4_identity();
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) CHECK(near(i.m[r][c], r == c ? 1.0f : 0.0f));

    Mat4 t = mat4_translate(vec3(1, 2, 3));
    CHECK(near(t.m[3][0], 1) && near(t.m[3][1], 2) && near(t.m[3][2], 3));
    Mat4 s = mat4_scale(vec3(2, 3, 4));
    CHECK(near(s.m[0][0], 2) && near(s.m[1][1], 3) && near(s.m[2][2], 4));

    // Multiplying by identity changes nothing; translations add
    Mat4 p = mat4_mul(t, i);
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) CHECK(near(p.m[r][c], t.m[r][c]));
    Mat4 tt = mat4_mul(t, mat4_translate(vec3(10, 20, 30)));
    CHECK(near(tt.m[3][0], 11) && near(tt.m[3][1], 22) && near(tt.m[3][2], 33));

    // A matrix from the identity quaternion is the identity
    Mat4 mq = mat4_from_quat(quat_identity());
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++) CHECK(near(mq.m[r][c], i.m[r][c]));

    // Perspective: Vulkan clip space has Y flipped, and w comes from -z
    Mat4 persp = mat4_perspective(OPX_DEG2RAD(90.0f), 2.0f, 0.1f, 100.0f);
    CHECK(near(persp.m[0][0], 0.5f) && near(persp.m[1][1], -1.0f) && near(persp.m[2][3], -1.0f));

    // Looking down -Z from the origin leaves the view matrix as an identity rotation
    Mat4 view = mat4_look_at(vec3(0, 0, 0), vec3(0, 0, -1), vec3(0, 1, 0));
    CHECK(near(view.m[0][0], 1) && near(view.m[1][1], 1) && near(view.m[2][2], 1));
    // Moving the eye back moves the world forward by the same amount
    Mat4 view2 = mat4_look_at(vec3(0, 0, 5), vec3(0, 0, 0), vec3(0, 1, 0));
    CHECK(near(view2.m[3][2], -5.0f));
}

static void test_macros(void) {
    CHECK(near(OPX_PI, 3.14159265f));
    CHECK(near(OPX_DEG2RAD(180.0f), OPX_PI));
    CHECK(near(OPX_RAD2DEG(OPX_PI), 180.0f));
    CHECK(OPX_CLAMP(5, 0, 3) == 3 && OPX_CLAMP(-2, 0, 3) == 0 && OPX_CLAMP(2, 0, 3) == 2);
    CHECK(OPX_MAX(2, 9) == 9 && OPX_MIN(2, 9) == 2);
}

int main(void) {
    test_vec2();
    test_vec3();
    test_quaternions();
    test_matrices();
    test_macros();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
