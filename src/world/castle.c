#include "world/castle.h"

/* Tuned by measurement (stone 157 kg at (-8,9,0), 5 s, max keep tilt from upright):
 *   density 2: 35 m/s 92.7 deg toppled, 30 m/s 93.4 deg toppled
 *   density 4: 35 m/s 94.2 deg toppled, 30 m/s 94.2 deg toppled
 *   density 6: 35 m/s 91.2 deg toppled, 30 m/s 14.6 deg NOT toppled
 *   density 8: 35 m/s NOT toppled
 * 4 is the largest density that topples at both speeds. */
static const b3Vec3 KEEP_HALF = {2.5f, 6.0f, 2.5f};
static const float KEEP_DENSITY = 4.0f;
static const float KEEP_FRICTION = 0.8f;
static const float TOPPLE_COS = 0.5f; /* cos(60 degrees) */

void castle_build(Castle *c, Physics *p, uint32_t seed, b3Vec3 base_pos) {
    (void)seed;
    *c = (Castle){0};
    b3Vec3 center = {base_pos.x, base_pos.y + KEEP_HALF.y, base_pos.z};
    CastleBlock *keep = &c->blocks[0];
    keep->half = KEEP_HALF;
    keep->start_pos = center;
    keep->body = physics_create_box(p, center, b3Quat_identity, KEEP_HALF, KEEP_DENSITY, KEEP_FRICTION, true);
    c->block_count = 1;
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
