---
title: Math
nav_order: 11
---

# Math

[math.h](https://github.com/gbudjeakp/Opxium/blob/main/include/opxium/math.h) is header-only with `static inline` functions.

| Type | Functions |
|------|-----------|
| `Vec2` | `vec2`, `add`, `sub`, `scale`, `dot`, `len`, `norm` |
| `Vec3` | `vec3`, `vec3_zero`, `add`, `sub`, `scale`, `neg`, `dot`, `len`, `norm`, `cross`, `lerp` |
| `Vec4` | `vec4`, `vec4_from_vec3` |
| `Quat` | `quat_identity`, `quat_axis_angle`, `quat_mul`, `quat_rotate` |
| `Mat4` | `mat4_identity`, `translate`, `scale`, `from_quat`, `mul`, `perspective`, `look_at` |

Macros: `OPX_PI`, `OPX_DEG2RAD`, `OPX_RAD2DEG`, `OPX_CLAMP`, `OPX_MAX`, `OPX_MIN`.

Vectors are unions, so you can use `v.x` or `v.v[0]`. Matrices are `m[4][4]`.
