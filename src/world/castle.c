#include "world/castle.h"

#include <math.h>

/* The base keep is one body: a light square shaft under a heavier, overhanging crown, which raises the
 * center of mass so realistic (descending, off-center) hits topple it. Tuned by measurement: 48 stone
 * hits per design (r 0.25 m, 2400 kg/m^3; 25 and 32 m/s; 0/25/45 deg descent; 30-90% of shaft height;
 * 0 or 1 m off-center), count toppled:
 *   solid 5x12x5 block, density 4:          14/48
 *   shaft d1.5 + crown d3/d4/d5:            47 / 46 / 46
 *   shaft d2.0 + crown d3/d4/d5:            46 / 46 / 43
 *   shaft d2.5 + crown d3/d4/d5:            44 / 41 / 38
 * Shaft 2 / crown 4 sits mid-plateau; it still stands after a level 15 m/s mid-height hit.
 * Grown keeps (castle_genome) add stories, legs, arms and counterweights to that trunk. */
static const float KEEP_FRICTION = 0.8f;
static const float BLOCK_FRICTION = 0.8f;
static const float WALL_DENSITY = 2.0f; /* same game units as the keep shaft */
static const float BUTTRESS_DENSITY = 2.0f;
static const float BANNER_DENSITY = 0.01f;
static const float DECK_DENSITY = 1.0f;
static const float TURRET_DENSITY = 2.0f;
static const b3Vec3 POLE_HALF = {0.08f, 1.5f, 0.08f};
static const b3Vec3 FLAG_HALF = {0.9f, 0.5f, 0.05f};
static const float ROD_HALF_W = 0.08f;
static const float PENDULUM_CONE = 1.047198f; /* 60 degrees */
static const float TOPPLE_COS = 0.5f;         /* cos(60 degrees) */
static const float GRAVITY = 9.81f;
static const float STAND_SECONDS = 2.0f;
static const float STAND_MAX_DRIFT = 0.3f;
static const int WELD_ARM_STEPS = 30; /* 0.5 s at the 60 Hz physics step */

static void push_block(Castle *c, b3BodyId body, b3Transform local, b3Vec3 half, CastleBlockKind kind) {
    if (c->block_count < CASTLE_MAX_BLOCKS) {
        c->blocks[c->block_count++] = (CastleBlock){body, local, half, b3Body_GetPosition(body), kind};
    }
}

static void add_shape(Castle *c, b3BodyId body, b3Transform local, b3Vec3 half, float density, CastleBlockKind kind) {
    physics_add_box_shape(body, local, half, density, KEEP_FRICTION);
    push_block(c, body, local, half, kind);
}

/* Rotation taking +y onto u (unit). */
static b3Quat y_onto(b3Vec3 u) {
    b3Vec3 axis = b3Cross(b3Vec3_axisY, u);
    float s = b3Length(axis);
    if (s < 1e-6f) {
        return u.y > 0.0f ? b3Quat_identity : b3MakeQuatFromAxisAngle(b3Vec3_axisX, B3_PI);
    }
    return b3MakeQuatFromAxisAngle(b3MulSV(1.0f / s, axis), atan2f(s, u.y));
}

/* Rotation taking +x onto the horizontal direction at yaw (0 = +z, pi/2 = +x). */
static b3Quat x_along_yaw(float yaw) {
    return b3MakeQuatFromAxisAngle(b3Vec3_axisY, yaw - 0.5f * B3_PI);
}

/* The keep: stories, crown, banner, arms and rigid counterweights on one trunk body; legs either as
 * trunk shapes or (brittle) as welded bodies; pendulum weights as separate bodies on spherical joints.
 * Castle-frame positions are relative to the footing center; trunk-local ones to the trunk origin
 * (bottom story center). */
static void build_keep(Castle *c, Physics *p, const CastleGenome *g, b3Transform frame, float footing) {
    b3Quat q = frame.q;
    b3Vec3 trunk_at = {0.0f, footing + castle_story_y(g, 0), 0.0f};
    b3Vec3 origin = b3TransformPoint(frame, trunk_at);
    b3Vec3 s0 = g->stories[0].half;
    b3BodyId trunk = physics_create_box(p, origin, q, s0, g->stories[0].density, KEEP_FRICTION, true);
    push_block(c, trunk, b3Transform_identity, s0, CASTLE_STONE);
    c->keep_index = 0;

    /* Castle-frame point (relative to the footing) -> trunk-local. */
#define TRUNK_LOCAL(v) b3Sub((b3Vec3){(v).x, footing + (v).y, (v).z}, trunk_at)

    /* Upper stories; the crown (first after the bottom story when there is only one) and its banner. */
    for (int k = 1; k < g->story_count; ++k) {
        b3Vec3 at = {0.0f, castle_story_y(g, k), 0.0f};
        add_shape(c, trunk, (b3Transform){TRUNK_LOCAL(at), b3Quat_identity}, g->stories[k].half, g->stories[k].density,
                  CASTLE_STONE);
    }
    int top = g->story_count - 1;
    float crown_y = castle_story_y(g, top) + g->stories[top].half.y + g->crown_half.y;
    b3Vec3 crown_at = {0.0f, crown_y, 0.0f};
    add_shape(c, trunk, (b3Transform){TRUNK_LOCAL(crown_at), b3Quat_identity}, g->crown_half, g->crown_density,
              CASTLE_STONE);
    b3Vec3 pole_at = {0.0f, crown_y + g->crown_half.y + POLE_HALF.y, 0.0f};
    add_shape(c, trunk, (b3Transform){TRUNK_LOCAL(pole_at), b3Quat_identity}, POLE_HALF, BANNER_DENSITY, CASTLE_BANNER);
    b3Vec3 flag_at = {FLAG_HALF.x, pole_at.y + POLE_HALF.y - FLAG_HALF.y, 0.0f};
    add_shape(c, trunk, (b3Transform){TRUNK_LOCAL(flag_at), b3Quat_identity}, FLAG_HALF, BANNER_DENSITY, CASTLE_BANNER);

    /* Arms (branches start at their parent's tip), with rigid or swinging counterweights at the tip. */
    for (int i = 0; i < g->arm_count; ++i) {
        const CastleArm *a = &g->arms[i];
        b3Vec3 start;
        b3Vec3 tip;
        castle_arm_ends(g, a, &start, &tip);
        b3Vec3 mid = b3Lerp(start, tip, 0.5f);
        b3Vec3 beam = {0.5f * a->length, CASTLE_ARM_HALF, CASTLE_ARM_HALF};
        add_shape(c, trunk, (b3Transform){TRUNK_LOCAL(mid), x_along_yaw(a->yaw)}, beam, CASTLE_ARM_DENSITY, CASTLE_STONE);
        if (a->cw_mass <= 0.0f) {
            continue;
        }
        b3Vec3 cw_half = {CASTLE_CW_HALF, CASTLE_CW_HALF, CASTLE_CW_HALF};
        float cw_density = a->cw_mass / (8.0f * CASTLE_CW_HALF * CASTLE_CW_HALF * CASTLE_CW_HALF);
        if (!a->pendulum) {
            b3Vec3 at = {tip.x, tip.y - CASTLE_ARM_HALF - CASTLE_CW_HALF, tip.z};
            add_shape(c, trunk, (b3Transform){TRUNK_LOCAL(at), b3Quat_identity}, cw_half, cw_density, CASTLE_STONE);
            continue;
        }
        /* Pendulum: a chain of links, each body's origin at its pivot with a rod hanging below it; the
         * last link carries the weight. */
        b3Quat down = b3MakeQuatFromAxisAngle(b3Vec3_axisX, 0.5f * B3_PI); /* frame z -> -y: the cone hangs */
        b3BodyId above = trunk;
        b3Vec3 pivot_above = TRUNK_LOCAL(tip);
        float drop = 0.0f;
        for (int k = 0; k <= a->extra_links; ++k) {
            float len = k == 0 ? CASTLE_PENDULUM_LINK : CASTLE_CHAIN_LINK;
            b3Vec3 anchor = {tip.x, footing + tip.y - drop, tip.z};
            b3BodyDef bd = b3DefaultBodyDef();
            bd.type = b3_dynamicBody;
            bd.position = b3TransformPoint(frame, anchor);
            bd.rotation = q;
            b3BodyId link = b3CreateBody(p->world, &bd);
            b3Vec3 rod_half = {ROD_HALF_W, 0.5f * len, ROD_HALF_W};
            add_shape(c, link, (b3Transform){{0.0f, -rod_half.y, 0.0f}, b3Quat_identity}, rod_half, CASTLE_ARM_DENSITY,
                      CASTLE_WOOD);
            if (k == a->extra_links) {
                b3Transform cw_local = {{0.0f, -len - CASTLE_CW_HALF, 0.0f}, b3Quat_identity};
                add_shape(c, link, cw_local, cw_half, cw_density, CASTLE_STONE);
            }
            b3SphericalJointDef jd = b3DefaultSphericalJointDef();
            jd.base.bodyIdA = above;
            jd.base.bodyIdB = link;
            jd.base.localFrameA = (b3Transform){pivot_above, down};
            jd.base.localFrameB = (b3Transform){{0.0f, 0.0f, 0.0f}, down};
            jd.enableConeLimit = true;
            jd.coneAngle = PENDULUM_CONE;
            b3CreateSphericalJoint(p->world, &jd);
            above = link;
            pivot_above = (b3Vec3){0.0f, -len, 0.0f};
            drop += len;
        }
    }

    /* Bridges: a loose turret beyond the arm, and a deck hinged at the arm's tip resting on the turret's top. */
    for (int b = 0; b < g->bridge_count; ++b) {
        const CastleArm *a = &g->arms[g->bridges[b].arm];
        b3Vec3 base;
        int blocks;
        castle_bridge_turret(g, b, &base, &blocks);
        b3Vec3 thalf = {CASTLE_TURRET_HALF, CASTLE_TURRET_HALF, CASTLE_TURRET_HALF};
        b3Quat tq = b3MulQuat(q, b3MakeQuatFromAxisAngle(b3Vec3_axisY, a->yaw));
        float pitch = 2.0f * CASTLE_TURRET_HALF + 0.01f;
        for (int k = 0; k < blocks; ++k) {
            b3Vec3 at = {base.x, footing + base.y + (float)k * pitch + 0.005f, base.z};
            b3BodyId body = physics_create_box(p, b3TransformPoint(frame, at), tq, thalf, TURRET_DENSITY, BLOCK_FRICTION, true);
            push_block(c, body, b3Transform_identity, thalf, CASTLE_STONE);
        }
        b3Vec3 hinge = castle_arm_tip(g, a);
        hinge.y += footing; /* footing-relative -> castle frame */
        b3Vec3 rest = {base.x, footing + base.y + (float)(blocks - 1) * pitch + CASTLE_TURRET_HALF +
                                   CASTLE_DECK_HALF_T + 0.01f, base.z};
        float run = hypotf(rest.x - hinge.x, rest.z - hinge.z);
        float tilt = atan2f(rest.y - hinge.y, run);
        float half_len = 0.5f * (sqrtf(run * run + (rest.y - hinge.y) * (rest.y - hinge.y)) + 0.6f * CASTLE_TURRET_HALF);
        b3Quat along = x_along_yaw(a->yaw); /* +x along the arm, +z the horizontal hinge axis */
        b3Quat dq = b3MulQuat(along, b3MakeQuatFromAxisAngle(b3Vec3_axisZ, tilt));
        b3Vec3 center = b3MulAdd(hinge, half_len, b3RotateVector(dq, b3Vec3_axisX));
        b3Vec3 dhalf = {half_len, CASTLE_DECK_HALF_T, CASTLE_DECK_HALF_W};
        b3BodyId deck =
            physics_create_box(p, b3TransformPoint(frame, center), b3MulQuat(q, dq), dhalf, DECK_DENSITY, BLOCK_FRICTION, true);
        push_block(c, deck, b3Transform_identity, dhalf, CASTLE_WOOD);
        b3RevoluteJointDef rd = b3DefaultRevoluteJointDef();
        rd.base.bodyIdA = trunk;
        rd.base.bodyIdB = deck;
        rd.base.localFrameA = (b3Transform){TRUNK_LOCAL(castle_arm_tip(g, a)), along};
        rd.base.localFrameB = (b3Transform){{-half_len, 0.0f, 0.0f}, b3MakeQuatFromAxisAngle(b3Vec3_axisZ, -tilt)};
        b3CreateRevoluteJoint(p->world, &rd);
    }

    /* Legs: boxes from the trunk's underside out and down to the footing. */
    b3Vec3 leg_half = {CASTLE_LEG_HALF, 0.5f * g->leg_length, CASTLE_LEG_HALF};
    float trunk_mass = b3Body_GetMass(trunk);
    c->weld_force_limit = CASTLE_BRITTLE_FACTOR * trunk_mass * GRAVITY / (float)(g->legs > 0 ? g->legs : 1);
    c->weld_torque_limit = c->weld_force_limit * g->leg_length;
    for (int i = 0; i < g->legs; ++i) {
        b3Vec3 root;
        b3Vec3 tip;
        castle_leg_ends(g, i, &root, &tip);
        b3Vec3 mid = b3Lerp(root, tip, 0.5f);
        b3Quat lq = y_onto(b3Normalize(b3Sub(root, tip))); /* leg +y points up to its root */
        if (!g->brittle_legs) {
            add_shape(c, trunk, (b3Transform){TRUNK_LOCAL(mid), lq}, leg_half, CASTLE_PART_DENSITY, CASTLE_STONE);
            continue;
        }
        b3Vec3 world_mid = b3TransformPoint(frame, (b3Vec3){mid.x, footing + mid.y, mid.z});
        b3BodyId leg = physics_create_box(p, world_mid, b3MulQuat(q, lq), leg_half, CASTLE_PART_DENSITY, KEEP_FRICTION, true);
        push_block(c, leg, b3Transform_identity, leg_half, CASTLE_STONE);
        b3WeldJointDef wd = b3DefaultWeldJointDef();
        wd.base.bodyIdA = trunk;
        wd.base.bodyIdB = leg;
        wd.base.localFrameA = (b3Transform){TRUNK_LOCAL(root), lq};
        wd.base.localFrameB = (b3Transform){{0.0f, leg_half.y, 0.0f}, b3Quat_identity};
        c->leg_welds[c->leg_weld_count++] = b3CreateWeldJoint(p->world, &wd);
    }
#undef TRUNK_LOCAL

    float lift = castle_trunk_lift(g);
    c->drop_win = lift > 0.0f ? 0.5f * lift : s0.y;
}

void castle_build(Castle *c, Physics *p, const CastleGenome *g, b3Vec3 base_pos, float facing_yaw) {
    *c = (Castle){0};
    b3Quat q = b3MakeQuatFromAxisAngle(b3Vec3_axisY, facing_yaw);
    b3Transform frame = {base_pos, q};
    b3Vec3 k = g->stories[0].half;

    /* The keep comes first so keep_index stays 0. */
    float footing = (float)g->plinth_steps * CASTLE_PLINTH_STEP_HEIGHT;
    build_keep(c, p, g, frame, footing);

    /* Plinth: static steps, the top one just under the keep. */
    for (int s = 0; s < g->plinth_steps; ++s) {
        float out = castle_plinth_margin(g) + CASTLE_PLINTH_STEP_MARGIN * (float)(g->plinth_steps - 1 - s);
        b3Vec3 half = {k.x + out, 0.5f * CASTLE_PLINTH_STEP_HEIGHT, k.z + out};
        b3Vec3 pos = b3TransformPoint(frame, (b3Vec3){0.0f, ((float)s + 0.5f) * CASTLE_PLINTH_STEP_HEIGHT, 0.0f});
        push_block(c, physics_create_box(p, pos, q, half, 1.0f, BLOCK_FRICTION, false), b3Transform_identity, half,
                   CASTLE_STONE);
    }

    /* Buttresses (solid foot only) lean on the back (+z), left (+x) and right (-x) faces. */
    static const float FACE_YAW[3] = {0.0f, 0.5f * B3_PI, -0.5f * B3_PI};
    float lean = CASTLE_BUTTRESS_LEAN;
    float hb = CASTLE_BUTTRESS_LENGTH * k.y;
    float t = CASTLE_BUTTRESS_HALF_T;
    b3Vec3 bhalf = {CASTLE_BUTTRESS_HALF_X, hb, t};
    for (int i = 0; i < g->buttresses && i < 3 && g->legs == 0; ++i) {
        float face = i == 0 ? k.z : k.x;
        /* In the face frame (outward normal +z): the long axis leans toward the keep, the inner top
         * edge touches the face and the inner bottom edge rests on the footing. */
        float cy = footing + hb * cosf(lean) + t * sinf(lean) + 0.01f;
        float cz = face + 0.02f + hb * sinf(lean) + t * cosf(lean);
        b3Quat fq = b3MakeQuatFromAxisAngle(b3Vec3_axisY, FACE_YAW[i]);
        b3Vec3 local = b3RotateVector(fq, (b3Vec3){0.0f, cy, cz});
        b3Quat rot = b3MulQuat(q, b3MulQuat(fq, b3MakeQuatFromAxisAngle(b3Vec3_axisX, -lean)));
        b3BodyId body =
            physics_create_box(p, b3TransformPoint(frame, local), rot, bhalf, BUTTRESS_DENSITY, BLOCK_FRICTION, true);
        push_block(c, body, b3Transform_identity, bhalf, CASTLE_STONE);
    }

    /* Wall arc in front (-z), running bond: odd courses have one block fewer, centered over the joints; the
     * full courses above them end in half blocks so nothing overhangs. */
    b3Vec3 whalf = {CASTLE_WALL_HALF_X, CASTLE_WALL_HALF_Y, CASTLE_WALL_HALF_Z};
    float radius = castle_wall_radius(g);
    float step = (2.0f * CASTLE_WALL_HALF_X + 0.05f) / radius;
    for (int row = 0; row < g->wall_courses; ++row) {
        float y = CASTLE_WALL_HALF_Y + (float)row * (2.0f * CASTLE_WALL_HALF_Y + 0.005f) + 0.005f;
        int count = g->wall_segments - (row & 1);
        for (int i = 0; i < count; ++i) {
            float a = ((float)i - 0.5f * (float)(count - 1)) * step;
            b3Vec3 half = whalf;
            bool end = i == 0 || i == count - 1;
            if (row > 0 && !(row & 1) && end) {
                half.x = 0.5f * CASTLE_WALL_HALF_X; /* the inner half, over the course below */
                a += (i == 0 ? 0.5f : -0.5f) * CASTLE_WALL_HALF_X / radius;
            }
            b3Vec3 local = {radius * sinf(a), y, -radius * cosf(a)};
            b3Quat rot = b3MulQuat(q, b3MakeQuatFromAxisAngle(b3Vec3_axisY, -a));
            b3BodyId body =
                physics_create_box(p, b3TransformPoint(frame, local), rot, half, WALL_DENSITY, BLOCK_FRICTION, true);
            push_block(c, body, b3Transform_identity, half, CASTLE_STONE);
        }
    }
}

void castle_update(Castle *c) {
    if (++c->settle_steps <= WELD_ARM_STEPS) {
        return;
    }
    for (int i = 0; i < c->leg_weld_count; ++i) {
        b3JointId j = c->leg_welds[i];
        if (B3_IS_NULL(j) || !b3Joint_IsValid(j)) {
            continue;
        }
        if (b3Length(b3Joint_GetConstraintForce(j)) > c->weld_force_limit ||
            b3Length(b3Joint_GetConstraintTorque(j)) > c->weld_torque_limit) {
            b3DestroyJoint(j, true);
            c->leg_welds[i] = b3_nullJointId;
            ++c->welds_broken;
        }
    }
}

bool castle_is_toppled(const Castle *c) {
    const CastleBlock *keep = &c->blocks[c->keep_index];
    b3Vec3 up = b3RotateVector(b3Body_GetRotation(keep->body), b3Vec3_axisY);
    if (up.y < TOPPLE_COS) {
        return true;
    }
    return b3Body_GetPosition(keep->body).y < keep->start_pos.y - c->drop_win;
}

bool castle_touches(const Castle *c, b3BodyId body) {
    b3ContactData contacts[16];
    int n = b3Body_GetContactData(body, contacts, 16);
    for (int k = 0; k < n; ++k) {
        b3BodyId a = b3Shape_GetBody(contacts[k].shapeIdA);
        b3BodyId other = B3_ID_EQUALS(a, body) ? b3Shape_GetBody(contacts[k].shapeIdB) : a;
        if (b3Body_GetType(other) != b3_dynamicBody) {
            continue; /* ground, plinth */
        }
        for (int i = 0; i < c->block_count; ++i) {
            if (B3_ID_EQUALS(c->blocks[i].body, other)) {
                return true;
            }
        }
    }
    return false;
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
        castle_update(&c);
    }
    bool ok = !castle_is_toppled(&c) && c.welds_broken == 0;
    /* Body origins: a pendulum's sits at its pivot, so a swinging weight does not count as drift. */
    for (int i = 0; i < c.block_count && ok; ++i) {
        const CastleBlock *b = &c.blocks[i];
        if (b3Body_GetType(b->body) == b3_dynamicBody) {
            ok = b3Distance(b3Body_GetPosition(b->body), b->start_pos) <= STAND_MAX_DRIFT;
        }
    }
    physics_shutdown(&p);
    return ok;
}
