#include "world/castle.h"

/* The keep is one body: a light square shaft under a heavier, overhanging crown,
 * which raises the center of mass so realistic (descending, off-center) hits topple it.
 * Tuned by measurement: 48 stone hits per design (r 0.25 m, 2400 kg/m^3; 25 and 32 m/s;
 * 0/25/45 deg descent; 30-90% of shaft height; 0 or 1 m off-center), count toppled:
 *   solid 5x12x5 block, density 4:          14/48
 *   shaft d1.5 + crown d3/d4/d5:            47 / 46 / 46
 *   shaft d2.0 + crown d3/d4/d5:            46 / 46 / 43
 *   shaft d2.5 + crown d3/d4/d5:            44 / 41 / 38
 * Shaft 2 / crown 4 sits mid-plateau; it still stands after a level 15 m/s mid-height hit. */
static const b3Vec3 SHAFT_HALF = {2.0f, 6.0f, 2.0f};
static const b3Vec3 CROWN_HALF = {3.0f, 1.0f, 3.0f};
static const float SHAFT_DENSITY = 2.0f;
static const float CROWN_DENSITY = 4.0f;
static const float KEEP_FRICTION = 0.8f;
static const float TOPPLE_COS = 0.5f; /* cos(60 degrees) */

void castle_build(Castle *c, Physics *p, uint32_t seed, b3Vec3 base_pos) {
    (void)seed;
    *c = (Castle){0};
    b3Vec3 center = {base_pos.x, base_pos.y + SHAFT_HALF.y, base_pos.z};
    b3BodyId body = physics_create_box(p, center, b3Quat_identity, SHAFT_HALF, SHAFT_DENSITY, KEEP_FRICTION, true);
    b3Transform crown_local = {{0.0f, SHAFT_HALF.y + CROWN_HALF.y, 0.0f}, b3Quat_identity};
    physics_add_box_shape(body, crown_local, CROWN_HALF, CROWN_DENSITY, KEEP_FRICTION);

    c->blocks[0] = (CastleBlock){body, b3Transform_identity, SHAFT_HALF, center};
    c->blocks[1] = (CastleBlock){body, crown_local, CROWN_HALF, center};
    c->block_count = 2;
    c->keep_index = 0;
}

bool castle_is_toppled(const Castle *c) {
    const CastleBlock *keep = &c->blocks[c->keep_index];
    b3Vec3 up = b3RotateVector(b3Body_GetRotation(keep->body), b3Vec3_axisY);
    if (up.y < TOPPLE_COS) {
        return true;
    }
    return b3Body_GetPosition(keep->body).y < keep->start_pos.y - keep->half.y;
}
