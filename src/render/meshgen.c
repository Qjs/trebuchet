#include "render/meshgen.h"

#include <math.h>
#include <stdlib.h>

typedef enum FaceRule { FACE_OUTWARD, FACE_UP } FaceRule;

static const b3Vec3 WHITE = {1.0f, 1.0f, 1.0f};

static b3Vec3 safe_normalize(b3Vec3 v) {
    float len = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len < 1e-8f) {
        return (b3Vec3){0.0f, 1.0f, 0.0f};
    }
    return (b3Vec3){v.x / len, v.y / len, v.z / len};
}

static void push_tri(Vertex *out, int *n, b3Vec3 a, b3Vec3 b, b3Vec3 c, b3Vec3 color, FaceRule rule) {
    b3Vec3 nrm = safe_normalize(b3Cross(b3Sub(b, a), b3Sub(c, a)));
    if (rule == FACE_OUTWARD) {
        b3Vec3 centroid = {(a.x + b.x + c.x) / 3.0f, (a.y + b.y + c.y) / 3.0f, (a.z + b.z + c.z) / 3.0f};
        if (b3Dot(nrm, centroid) < 0.0f) {
            nrm = b3Neg(nrm);
        }
    } else if (nrm.y < 0.0f) {
        nrm = b3Neg(nrm);
    }
    b3Vec3 pts[3] = {a, b, c};
    for (int i = 0; i < 3; ++i) {
        Vertex *v = &out[(*n)++];
        v->pos[0] = pts[i].x;
        v->pos[1] = pts[i].y;
        v->pos[2] = pts[i].z;
        v->normal[0] = nrm.x;
        v->normal[1] = nrm.y;
        v->normal[2] = nrm.z;
        v->color[0] = color.x;
        v->color[1] = color.y;
        v->color[2] = color.z;
    }
}

static void push_quad(Vertex *out, int *n, b3Vec3 a, b3Vec3 b, b3Vec3 c, b3Vec3 d, b3Vec3 color, FaceRule rule) {
    push_tri(out, n, a, b, c, color, rule);
    push_tri(out, n, a, c, d, color, rule);
}

Vertex *meshgen_cube(int *count) {
    static const float UV[4][2] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}};
    Vertex *v = malloc(36 * sizeof *v);
    if (!v) {
        *count = 0;
        return NULL;
    }
    int n = 0;
    for (int axis = 0; axis < 3; ++axis) {
        for (int si = 0; si < 2; ++si) {
            b3Vec3 c[4];
            for (int k = 0; k < 4; ++k) {
                float p[3];
                p[axis] = si ? 1.0f : -1.0f;
                p[(axis + 1) % 3] = UV[k][0];
                p[(axis + 2) % 3] = UV[k][1];
                c[k] = (b3Vec3){p[0], p[1], p[2]};
            }
            push_quad(v, &n, c[0], c[1], c[2], c[3], WHITE, FACE_OUTWARD);
        }
    }
    *count = n;
    return v;
}

Vertex *meshgen_cylinder(int sides, int *count) {
    Vertex *v = malloc((size_t)(12 * sides) * sizeof *v);
    if (!v) {
        *count = 0;
        return NULL;
    }
    int n = 0;
    b3Vec3 top = {0.0f, 1.0f, 0.0f};
    b3Vec3 bottom = {0.0f, -1.0f, 0.0f};
    for (int k = 0; k < sides; ++k) {
        float a0 = 2.0f * B3_PI * (float)k / (float)sides;
        float a1 = 2.0f * B3_PI * (float)(k + 1) / (float)sides;
        b3Vec3 b0 = {cosf(a0), -1.0f, sinf(a0)};
        b3Vec3 b1 = {cosf(a1), -1.0f, sinf(a1)};
        b3Vec3 t0 = {cosf(a0), 1.0f, sinf(a0)};
        b3Vec3 t1 = {cosf(a1), 1.0f, sinf(a1)};
        push_quad(v, &n, b0, b1, t1, t0, WHITE, FACE_OUTWARD);
        push_tri(v, &n, top, t0, t1, WHITE, FACE_OUTWARD);
        push_tri(v, &n, bottom, b1, b0, WHITE, FACE_OUTWARD);
    }
    *count = n;
    return v;
}

static b3Vec3 sphere_point(float theta, float phi) {
    return (b3Vec3){sinf(theta) * cosf(phi), cosf(theta), sinf(theta) * sinf(phi)};
}

Vertex *meshgen_sphere(int slices, int stacks, int *count) {
    Vertex *v = malloc((size_t)(6 * slices * stacks) * sizeof *v);
    if (!v) {
        *count = 0;
        return NULL;
    }
    int n = 0;
    for (int i = 0; i < stacks; ++i) {
        float th0 = B3_PI * (float)i / (float)stacks;
        float th1 = B3_PI * (float)(i + 1) / (float)stacks;
        for (int j = 0; j < slices; ++j) {
            float ph0 = 2.0f * B3_PI * (float)j / (float)slices;
            float ph1 = 2.0f * B3_PI * (float)(j + 1) / (float)slices;
            b3Vec3 a = sphere_point(th0, ph0);
            b3Vec3 b = sphere_point(th0, ph1);
            b3Vec3 c = sphere_point(th1, ph1);
            b3Vec3 d = sphere_point(th1, ph0);
            if (i == 0) {
                push_tri(v, &n, a, c, d, WHITE, FACE_OUTWARD);
            } else if (i == stacks - 1) {
                push_tri(v, &n, a, b, c, WHITE, FACE_OUTWARD);
            } else {
                push_quad(v, &n, a, b, c, d, WHITE, FACE_OUTWARD);
            }
        }
    }
    *count = n;
    return v;
}

b3Vec3 meshgen_band_color(float h) {
    if (h < 0.0f) {
        return (b3Vec3){0.70f, 0.65f, 0.45f}; /* seabed */
    }
    if (h < 1.5f) {
        return (b3Vec3){0.86f, 0.80f, 0.55f}; /* sand */
    }
    if (h < 16.0f) {
        return (b3Vec3){0.35f, 0.60f, 0.25f}; /* grass */
    }
    if (h < 30.0f) {
        return (b3Vec3){0.50f, 0.47f, 0.43f}; /* rock */
    }
    return (b3Vec3){0.95f, 0.95f, 0.97f}; /* snow */
}

/* Unit cone: base radius 1 at y = 0, apex at y = 1. */
static Vertex *unit_cone(int sides, int *count) {
    Vertex *v = malloc((size_t)(6 * sides) * sizeof *v);
    if (!v) {
        *count = 0;
        return NULL;
    }
    int n = 0;
    b3Vec3 apex = {0.0f, 1.0f, 0.0f};
    b3Vec3 center = {0.0f, 0.0f, 0.0f};
    for (int k = 0; k < sides; ++k) {
        float a0 = 2.0f * B3_PI * (float)k / (float)sides;
        float a1 = 2.0f * B3_PI * (float)(k + 1) / (float)sides;
        b3Vec3 b0 = {cosf(a0), 0.0f, sinf(a0)};
        b3Vec3 b1 = {cosf(a1), 0.0f, sinf(a1)};
        push_tri(v, &n, apex, b0, b1, WHITE, FACE_OUTWARD);
        push_tri(v, &n, center, b1, b0, WHITE, FACE_OUTWARD);
        for (int i = n - 3; i < n; ++i) { /* base cap faces down: FACE_OUTWARD cannot tell at centroid y == 0 */
            v[i].normal[0] = 0.0f;
            v[i].normal[1] = -1.0f;
            v[i].normal[2] = 0.0f;
        }
    }
    *count = n;
    return v;
}

static void append_scaled(Vertex *dst, int *n, const Vertex *src, int src_count, b3Vec3 offset, b3Vec3 scale,
                          b3Vec3 color) {
    for (int i = 0; i < src_count; ++i) {
        Vertex *d = &dst[(*n)++];
        *d = src[i];
        d->pos[0] = src[i].pos[0] * scale.x + offset.x;
        d->pos[1] = src[i].pos[1] * scale.y + offset.y;
        d->pos[2] = src[i].pos[2] * scale.z + offset.z;
        b3Vec3 nrm = safe_normalize(
            (b3Vec3){src[i].normal[0] / scale.x, src[i].normal[1] / scale.y, src[i].normal[2] / scale.z});
        d->normal[0] = nrm.x;
        d->normal[1] = nrm.y;
        d->normal[2] = nrm.z;
        d->color[0] = color.x;
        d->color[1] = color.y;
        d->color[2] = color.z;
    }
}

Vertex *meshgen_scatter(const Scatter *s, int *count) {
    *count = 0;
    int cyl_n = 0, cone_n = 0, sph_n = 0;
    Vertex *cyl = meshgen_cylinder(8, &cyl_n);
    Vertex *cone = unit_cone(8, &cone_n);
    Vertex *sph = meshgen_sphere(6, 4, &sph_n);
    size_t cap = (size_t)s->tree_count * (size_t)(cyl_n + cone_n) + (size_t)s->bush_count * (size_t)sph_n;
    Vertex *out = (cyl && cone && sph) ? malloc((cap ? cap : 1) * sizeof *out) : NULL;
    if (out) {
        int n = 0;
        for (int i = 0; i < s->tree_count; ++i) {
            const ScatterTree *t = &s->trees[i];
            float h = TREE_TRUNK_HEIGHT * t->scale;
            float tr = TREE_TRUNK_RADIUS * t->scale;
            float cr = TREE_CANOPY_RADIUS * t->scale;
            append_scaled(out, &n, cyl, cyl_n, (b3Vec3){t->pos.x, t->pos.y + h * 0.5f, t->pos.z},
                          (b3Vec3){tr, h * 0.5f, tr}, (b3Vec3){0.40f, 0.27f, 0.15f});
            float base = 0.55f * h;
            float apex = 1.9f * h;
            append_scaled(out, &n, cone, cone_n, (b3Vec3){t->pos.x, t->pos.y + base, t->pos.z},
                          (b3Vec3){cr, apex - base, cr}, (b3Vec3){0.16f, 0.42f, 0.18f});
        }
        for (int i = 0; i < s->bush_count; ++i) {
            const ScatterBush *b = &s->bushes[i];
            float r = b->radius;
            append_scaled(out, &n, sph, sph_n, (b3Vec3){b->pos.x, b->pos.y + 0.3f * r, b->pos.z},
                          (b3Vec3){r, 0.6f * r, r}, (b3Vec3){0.22f, 0.48f, 0.20f});
        }
        *count = n;
    }
    free(cyl);
    free(cone);
    free(sph);
    return out;
}

Vertex *meshgen_terrain(const Island *is, int *count) {
    int g = is->params.grid_n;
    Vertex *v = malloc((size_t)(g - 1) * (size_t)(g - 1) * 6u * sizeof *v);
    if (!v) {
        *count = 0;
        return NULL;
    }
    int n = 0;
    for (int z = 0; z < g - 1; ++z) {
        for (int x = 0; x < g - 1; ++x) {
            b3Vec3 p00 = island_grid_pos(is, x, z);
            b3Vec3 p10 = island_grid_pos(is, x + 1, z);
            b3Vec3 p01 = island_grid_pos(is, x, z + 1);
            b3Vec3 p11 = island_grid_pos(is, x + 1, z + 1);
            push_tri(v, &n, p00, p10, p11, meshgen_band_color((p00.y + p10.y + p11.y) / 3.0f), FACE_UP);
            push_tri(v, &n, p00, p11, p01, meshgen_band_color((p00.y + p11.y + p01.y) / 3.0f), FACE_UP);
        }
    }
    *count = n;
    return v;
}

Vertex *meshgen_water(float half_size, float y, int *count) {
    Vertex *v = malloc(6 * sizeof *v);
    if (!v) {
        *count = 0;
        return NULL;
    }
    int n = 0;
    b3Vec3 a = {-half_size, y, -half_size};
    b3Vec3 b = {half_size, y, -half_size};
    b3Vec3 c = {half_size, y, half_size};
    b3Vec3 d = {-half_size, y, half_size};
    push_quad(v, &n, a, b, c, d, WHITE, FACE_UP);
    *count = n;
    return v;
}
