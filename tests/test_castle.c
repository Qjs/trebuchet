#include "world/castle.h"
#include "world/trebuchet.h"
#include "unity.h"

#include <math.h>

static void castle_sim(Physics *p, float seconds) {
    int n = (int)(seconds / PHYSICS_DT + 0.5f);
    for (int i = 0; i < n; ++i) {
        physics_step(p, PHYSICS_DT);
    }
}

void test_castle_stands_on_its_own(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    Castle c;
    CastleGenome g = castle_genome_base();
    castle_build(&c, &p, &g, (b3Vec3){0.0f, 0.0f, 0.0f}, 0.0f);
    TEST_ASSERT_EQUAL_INT(4, c.block_count); /* shaft, crown, banner pole and flag */
    castle_sim(&p, 5.0f);
    TEST_ASSERT_FALSE(castle_is_toppled(&c));
    physics_shutdown(&p);
}

void test_castle_tilted_block_reports_toppled(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    Castle c;
    CastleGenome g = castle_genome_base();
    castle_build(&c, &p, &g, (b3Vec3){0.0f, 0.0f, 0.0f}, 0.0f);
    b3BodyId keep = c.blocks[c.keep_index].body;
    b3Body_SetTransform(keep, b3Body_GetPosition(keep),
                        b3MakeQuatFromAxisAngle(b3Vec3_axisX, 70.0f * (B3_PI / 180.0f)));
    TEST_ASSERT_TRUE(castle_is_toppled(&c));
    physics_shutdown(&p);
}

void test_castle_dropped_block_reports_toppled(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    Castle c;
    CastleGenome g = castle_genome_base();
    castle_build(&c, &p, &g, (b3Vec3){0.0f, 0.0f, 0.0f}, 0.0f);
    CastleBlock *b = &c.blocks[c.keep_index];
    b3Vec3 low = {b->start_pos.x, b->start_pos.y - b->half.y - 0.5f, b->start_pos.z};
    b3Body_SetTransform(b->body, low, b3Quat_identity);
    TEST_ASSERT_TRUE(castle_is_toppled(&c));
    physics_shutdown(&p);
}

/* Fires a default stone (r = 0.25 m, 2400 kg/m^3) along +x, descending at descent_deg,
 * so it strikes the keep's -x face at height y. */
static void fire_stone(Physics *p, float y, float descent_deg, float speed) {
    float a = descent_deg * (B3_PI / 180.0f);
    b3Vec3 dir = {cosf(a), -sinf(a), 0.0f};
    b3Vec3 hit = {-2.0f, y, 0.0f};
    b3BodyDef bd = b3DefaultBodyDef();
    bd.type = b3_dynamicBody;
    bd.position = (b3Vec3){hit.x - 3.0f * dir.x, hit.y - 3.0f * dir.y, 0.0f};
    bd.linearVelocity = (b3Vec3){speed * dir.x, speed * dir.y, 0.0f};
    bd.isBullet = true;
    b3BodyId stone = b3CreateBody(p->world, &bd);
    b3ShapeDef sd = b3DefaultShapeDef();
    sd.density = 2400.0f;
    b3Sphere s = {{0.0f, 0.0f, 0.0f}, 0.25f};
    b3CreateSphereShape(stone, &sd, &s);
}

static bool castle_after_hit(float y, float descent_deg, float speed) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    Castle c;
    CastleGenome g = castle_genome_base();
    castle_build(&c, &p, &g, (b3Vec3){0.0f, 0.0f, 0.0f}, 0.0f);
    castle_sim(&p, 0.5f);
    fire_stone(&p, y, descent_deg, speed);
    castle_sim(&p, 5.0f);
    bool toppled = castle_is_toppled(&c);
    physics_shutdown(&p);
    return toppled;
}

void test_castle_crown_shares_keep_body(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    Castle c;
    CastleGenome g = castle_genome_base();
    castle_build(&c, &p, &g, (b3Vec3){0.0f, 0.0f, 0.0f}, 0.0f);
    const CastleBlock *shaft = &c.blocks[c.keep_index];
    const CastleBlock *crown = &c.blocks[1];
    TEST_ASSERT_TRUE(B3_ID_EQUALS(shaft->body, crown->body));
    TEST_ASSERT_GREATER_THAN_FLOAT(shaft->half.y, crown->local.p.y);
    TEST_ASSERT_GREATER_THAN_FLOAT(shaft->half.x, crown->half.x); /* overhangs */
    physics_shutdown(&p);
}

void test_castle_topples_from_descending_mid_hit(void) {
    TEST_ASSERT_TRUE(castle_after_hit(6.0f, 45.0f, 28.0f));
}

void test_castle_topples_from_level_low_hit(void) {
    TEST_ASSERT_TRUE(castle_after_hit(3.6f, 0.0f, 25.0f));
}

void test_castle_survives_weak_hit(void) {
    TEST_ASSERT_FALSE(castle_after_hit(6.0f, 0.0f, 12.0f));
}

static bool rig_touches(const Castle *c, const Trebuchet *t) {
    bool touch = castle_touches(c, t->chassis) || castle_touches(c, t->arm);
    for (int i = 0; i < 4; ++i) {
        touch |= castle_touches(c, t->wheels[i]);
    }
    return touch;
}

void test_castle_touches_a_ramming_rig(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    static Castle c;
    CastleGenome g = castle_genome_base();
    castle_build(&c, &p, &g, (b3Vec3){0.0f, 0.0f, 0.0f}, 0.0f);
    Trebuchet t;
    TrebuchetSpec spec = trebuchet_default_spec();
    trebuchet_build(&t, &p, &spec, (b3Vec3){0.0f, 1.3f, -20.0f}, 0.0f, -20.0f); /* facing the keep along +z */
    TrebuchetInput in = {0};
    bool touched = false;
    for (int i = 0; i < 60; ++i) { /* parked 20 m away: no contact */
        trebuchet_apply_input(&t, &in, PHYSICS_DT);
        physics_step(&p, PHYSICS_DT);
        touched |= rig_touches(&c, &t);
    }
    TEST_ASSERT_FALSE(touched);
    in.throttle = 1.0f;
    for (int i = 0; i < 600 && !touched; ++i) {
        trebuchet_apply_input(&t, &in, PHYSICS_DT);
        physics_step(&p, PHYSICS_DT);
        touched = rig_touches(&c, &t);
    }
    TEST_ASSERT_TRUE(touched);
    physics_shutdown(&p);
}
