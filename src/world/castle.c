#include "world/castle.h"

#include <math.h>

/* The keep is one body: a light square shaft under a heavier, overhanging crown,
 * which raises the center of mass so realistic (descending, off-center) hits topple it.
 * Tuned by measurement: 48 stone hits per design (r 0.25 m, 2400 kg/m^3; 25 and 32 m/s;
 * 0/25/45 deg descent; 30-90% of shaft height; 0 or 1 m off-center), count toppled:
 *   solid 5x12x5 block, density 4:          14/48
 *   shaft d1.5 + crown d3/d4/d5:            47 / 46 / 46
 *   shaft d2.0 + crown d3/d4/d5:            46 / 46 / 43
 *   shaft d2.5 + crown d3/d4/d5:            44 / 41 / 38
 * Shaft 2 / crown 4 sits mid-plateau; it still stands after a level 15 m/s mid-height hit. */
static const float KEEP_FRICTION = 0.8f;
static const float BLOCK_FRICTION = 0.8f;
static const float WALL_DENSITY = 2.0f;      /* same game units as the keep shaft */
static const float BUTTRESS_DENSITY = 2.0f;
static const float TOPPLE_COS = 0.5f; /* cos(60 degrees) */
static const float STAND_SECONDS = 2.0f;
static const float STAND_MAX_DRIFT = 0.3f;

static void push_block(Castle *c, b3BodyId body, b3Transform local, b3Vec3 half) {
    if (c->block_count < CASTLE_MAX_BLOCKS) {
        c->blocks[c->block_count++] = (CastleBlock){body, local, half, b3Body_GetPosition(body)};
    }
}

/* Castle-local point to world. */
static b3Vec3 to_world(b3Transform frame, b3Vec3 local) {
    return b3TransformPoint(frame, local);
}

void castle_build(Castle *c, Physics *p, const CastleGenome *g, b3Vec3 base_pos, float facing_yaw) {
    *c = (Castle){0};
    b3Quat q = b3MakeQuatFromAxisAngle(b3Vec3_axisY, facing_yaw);
    b3Transform frame = {base_pos, q};
    b3Vec3 k = g->keep_half;
    b3Vec3 cr = g->crown_half;

    /* The keep comes first so keep_index stays 0: a light shaft under a heavier, overhanging crown. */
    float keep_base = (float)g->plinth_steps * CASTLE_PLINTH_STEP_HEIGHT;
    b3Vec3 center = to_world(frame, (b3Vec3){0.0f, keep_base + k.y, 0.0f});
    b3BodyId keep = physics_create_box(p, center, q, k, g->shaft_density, KEEP_FRICTION, true);
    b3Transform crown_local = {{0.0f, k.y + cr.y, 0.0f}, b3Quat_identity};
    physics_add_box_shape(keep, crown_local, cr, g->crown_density, KEEP_FRICTION);
    push_block(c, keep, b3Transform_identity, k);
    push_block(c, keep, crown_local, cr);
    c->keep_index = 0;

    /* Plinth: static steps, the top one just under the keep. */
    for (int s = 0; s < g->plinth_steps; ++s) {
        float out = castle_plinth_margin(g) + CASTLE_PLINTH_STEP_MARGIN * (float)(g->plinth_steps - 1 - s);
        b3Vec3 half = {k.x + out, 0.5f * CASTLE_PLINTH_STEP_HEIGHT, k.z + out};
        b3Vec3 pos = to_world(frame, (b3Vec3){0.0f, ((float)s + 0.5f) * CASTLE_PLINTH_STEP_HEIGHT, 0.0f});
        push_block(c, physics_create_box(p, pos, q, half, 1.0f, BLOCK_FRICTION, false), b3Transform_identity, half);
    }

    /* Buttresses lean on the back (+z), left (+x) and right (-x) faces, feet on the keep's footing. */
    static const float FACE_YAW[3] = {0.0f, 0.5f * B3_PI, -0.5f * B3_PI};
    float lean = CASTLE_BUTTRESS_LEAN;
    float hb = CASTLE_BUTTRESS_LENGTH * k.y;
    float t = CASTLE_BUTTRESS_HALF_T;
    b3Vec3 bhalf = {CASTLE_BUTTRESS_HALF_X, hb, t};
    for (int i = 0; i < g->buttresses && i < 3; ++i) {
        float face = i == 0 ? k.z : k.x;
        /* In the face frame (outward normal +z): the long axis leans toward the keep, the inner top
         * edge touches the face and the inner bottom edge rests on the footing. */
        float cy = keep_base + hb * cosf(lean) + t * sinf(lean) + 0.01f;
        float cz = face + 0.02f + hb * sinf(lean) + t * cosf(lean);
        b3Quat fq = b3MakeQuatFromAxisAngle(b3Vec3_axisY, FACE_YAW[i]);
        b3Vec3 local = b3RotateVector(fq, (b3Vec3){0.0f, cy, cz});
        b3Quat rot = b3MulQuat(q, b3MulQuat(fq, b3MakeQuatFromAxisAngle(b3Vec3_axisX, -lean)));
        b3BodyId body = physics_create_box(p, to_world(frame, local), rot, bhalf, BUTTRESS_DENSITY, BLOCK_FRICTION, true);
        push_block(c, body, b3Transform_identity, bhalf);
    }

    /* Wall arc in front (-z), running bond: odd courses have one block fewer, centered over the joints. */
    b3Vec3 whalf = {CASTLE_WALL_HALF_X, CASTLE_WALL_HALF_Y, CASTLE_WALL_HALF_Z};
    float radius = castle_wall_radius(g);
    float step = (2.0f * CASTLE_WALL_HALF_X + 0.05f) / radius;
    for (int row = 0; row < g->wall_courses; ++row) {
        float y = CASTLE_WALL_HALF_Y + (float)row * (2.0f * CASTLE_WALL_HALF_Y + 0.02f) + 0.01f;
        int count = g->wall_segments - (row & 1);
        for (int i = 0; i < count; ++i) {
            float a = ((float)i - 0.5f * (float)(count - 1)) * step;
            b3Vec3 local = {radius * sinf(a), y, -radius * cosf(a)};
            b3Quat rot = b3MulQuat(q, b3MakeQuatFromAxisAngle(b3Vec3_axisY, -a));
            b3BodyId body = physics_create_box(p, to_world(frame, local), rot, whalf, WALL_DENSITY, BLOCK_FRICTION, true);
            push_block(c, body, b3Transform_identity, whalf);
        }
    }
}

bool castle_is_toppled(const Castle *c) {
    const CastleBlock *keep = &c->blocks[c->keep_index];
    b3Vec3 up = b3RotateVector(b3Body_GetRotation(keep->body), b3Vec3_axisY);
    if (up.y < TOPPLE_COS) {
        return true;
    }
    return b3Body_GetPosition(keep->body).y < keep->start_pos.y - keep->half.y;
}

bool castle_stands(const CastleGenome *g) {
    Physics p;
    physics_init(&p);
    if (!physics_create_flat_ground(&p, 200.0f)) {
        physics_shutdown(&p);
        return false;
    }
    static Castle c; /* large; keep it off the stack */
    castle_build(&c, &p, g, (b3Vec3){0.0f, 0.0f, 0.0f}, 0.0f);
    int n = (int)(STAND_SECONDS / PHYSICS_DT + 0.5f);
    for (int i = 0; i < n; ++i) {
        physics_step(&p, PHYSICS_DT);
    }
    bool ok = !castle_is_toppled(&c);
    for (int i = 0; i < c.block_count && ok; ++i) {
        const CastleBlock *b = &c.blocks[i];
        if (b3Body_GetType(b->body) == b3_dynamicBody) {
            ok = b3Distance(b3Body_GetPosition(b->body), b->start_pos) <= STAND_MAX_DRIFT;
        }
    }
    physics_shutdown(&p);
    return ok;
}
