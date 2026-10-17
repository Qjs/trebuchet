#include "world/castle.h"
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
    castle_build(&c, &p, 1u, (b3Vec3){0.0f, 0.0f, 0.0f});
    TEST_ASSERT_EQUAL_INT(1, c.block_count);
    castle_sim(&p, 5.0f);
    TEST_ASSERT_FALSE(castle_is_toppled(&c));
    physics_shutdown(&p);
}

void test_castle_tilted_block_reports_toppled(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    Castle c;
    castle_build(&c, &p, 1u, (b3Vec3){0.0f, 0.0f, 0.0f});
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
    castle_build(&c, &p, 1u, (b3Vec3){0.0f, 0.0f, 0.0f});
    CastleBlock *b = &c.blocks[c.keep_index];
    b3Vec3 low = {b->start_pos.x, b->start_pos.y - b->half.y - 0.5f, b->start_pos.z};
    b3Body_SetTransform(b->body, low, b3Quat_identity);
    TEST_ASSERT_TRUE(castle_is_toppled(&c));
    physics_shutdown(&p);
}

void test_castle_topples_from_full_power_hit(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    Castle c;
    castle_build(&c, &p, 1u, (b3Vec3){0.0f, 0.0f, 0.0f});
    castle_sim(&p, 0.5f);

    /* A default stone (r = 0.25 m, 2400 kg/m^3) at 35 m/s into the upper third. */
    b3BodyDef bd = b3DefaultBodyDef();
    bd.type = b3_dynamicBody;
    bd.position = (b3Vec3){-8.0f, 9.0f, 0.0f};
    bd.linearVelocity = (b3Vec3){35.0f, 0.0f, 0.0f};
    bd.gravityScale = 0.0f;
    bd.isBullet = true;
    b3BodyId stone = b3CreateBody(p.world, &bd);
    b3ShapeDef sd = b3DefaultShapeDef();
    sd.density = 2400.0f;
    b3Sphere s = {{0.0f, 0.0f, 0.0f}, 0.25f};
    b3CreateSphereShape(stone, &sd, &s);

    castle_sim(&p, 5.0f);
    TEST_ASSERT_TRUE(castle_is_toppled(&c));
    physics_shutdown(&p);
}

void test_castle_topples_from_reduced_speed_hit(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    Castle c;
    castle_build(&c, &p, 1u, (b3Vec3){0.0f, 0.0f, 0.0f});
    castle_sim(&p, 0.5f);

    /* A default stone (r = 0.25 m, 2400 kg/m^3) at 30 m/s into the upper third. */
    b3BodyDef bd = b3DefaultBodyDef();
    bd.type = b3_dynamicBody;
    bd.position = (b3Vec3){-8.0f, 9.0f, 0.0f};
    bd.linearVelocity = (b3Vec3){30.0f, 0.0f, 0.0f};
    bd.gravityScale = 0.0f;
    bd.isBullet = true;
    b3BodyId stone = b3CreateBody(p.world, &bd);
    b3ShapeDef sd = b3DefaultShapeDef();
    sd.density = 2400.0f;
    b3Sphere s = {{0.0f, 0.0f, 0.0f}, 0.25f};
    b3CreateSphereShape(stone, &sd, &s);

    castle_sim(&p, 5.0f);
    TEST_ASSERT_TRUE(castle_is_toppled(&c));
    physics_shutdown(&p);
}
