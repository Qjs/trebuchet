#ifndef TREB_RENDER_MAT4_H
#define TREB_RENDER_MAT4_H

#include <box3d/math_functions.h>
#include <math.h>
#include <string.h>

/* Column-major 4x4 matrices: m[col * 4 + row]. */

static inline void mat4_identity(float m[16]) {
    memset(m, 0, sizeof(float) * 16);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

static inline void mat4_mul(float out[16], const float a[16], const float b[16]) {
    float r[16];
    for (int c = 0; c < 4; ++c) {
        for (int row = 0; row < 4; ++row) {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) {
                s += a[k * 4 + row] * b[c * 4 + k];
            }
            r[c * 4 + row] = s;
        }
    }
    memcpy(out, r, sizeof r);
}

static inline void mat4_perspective(float m[16], float fovy, float aspect, float zn, float zf) {
    float f = 1.0f / tanf(0.5f * fovy);
    memset(m, 0, sizeof(float) * 16);
    m[0] = f / aspect;
    m[5] = f;
    m[10] = (zf + zn) / (zn - zf);
    m[11] = -1.0f;
    m[14] = 2.0f * zf * zn / (zn - zf);
}

static inline void mat4_look_at(float m[16], b3Vec3 eye, b3Vec3 target, b3Vec3 up) {
    b3Vec3 f = b3Normalize(b3Sub(target, eye));
    b3Vec3 s = b3Normalize(b3Cross(f, up));
    b3Vec3 u = b3Cross(s, f);
    m[0] = s.x;
    m[4] = s.y;
    m[8] = s.z;
    m[12] = -b3Dot(s, eye);
    m[1] = u.x;
    m[5] = u.y;
    m[9] = u.z;
    m[13] = -b3Dot(u, eye);
    m[2] = -f.x;
    m[6] = -f.y;
    m[10] = -f.z;
    m[14] = b3Dot(f, eye);
    m[3] = m[7] = m[11] = 0.0f;
    m[15] = 1.0f;
}

/* Translation * Rotation(q) * Scale */
static inline void mat4_from_transform(float m[16], b3Vec3 p, b3Quat q, b3Vec3 scale) {
    float x = q.v.x, y = q.v.y, z = q.v.z, w = q.s;
    m[0] = (1.0f - 2.0f * (y * y + z * z)) * scale.x;
    m[1] = (2.0f * (x * y + w * z)) * scale.x;
    m[2] = (2.0f * (x * z - w * y)) * scale.x;
    m[3] = 0.0f;
    m[4] = (2.0f * (x * y - w * z)) * scale.y;
    m[5] = (1.0f - 2.0f * (x * x + z * z)) * scale.y;
    m[6] = (2.0f * (y * z + w * x)) * scale.y;
    m[7] = 0.0f;
    m[8] = (2.0f * (x * z + w * y)) * scale.z;
    m[9] = (2.0f * (y * z - w * x)) * scale.z;
    m[10] = (1.0f - 2.0f * (x * x + y * y)) * scale.z;
    m[11] = 0.0f;
    m[12] = p.x;
    m[13] = p.y;
    m[14] = p.z;
    m[15] = 1.0f;
}

#endif
