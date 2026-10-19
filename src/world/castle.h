#ifndef TREB_WORLD_CASTLE_H
#define TREB_WORLD_CASTLE_H

#include "physics/physics.h"
#include "world/castle_genome.h"

#include <stdbool.h>
#include <stdint.h>

#define CASTLE_MAX_BLOCKS 256

typedef enum CastleBlockKind { CASTLE_STONE, CASTLE_BANNER, CASTLE_WOOD } CastleBlockKind;

/* One box of the castle. Several blocks may share a body (a compound piece);
 * local places the box within its body. */
typedef struct CastleBlock {
    b3BodyId body;
    b3Transform local;
    b3Vec3 half;
    b3Vec3 start_pos;
    CastleBlockKind kind;
} CastleBlock;

typedef struct Castle {
    CastleBlock blocks[CASTLE_MAX_BLOCKS];
    int block_count;
    int keep_index;  /* bottom story of the trunk: the body whose fall wins the match */
    float drop_win;  /* the trunk counts as toppled once it drops this far */
    b3JointId leg_welds[CASTLE_MAX_LEGS]; /* brittle legs; null once snapped */
    int leg_weld_count;
    float weld_force_limit;
    float weld_torque_limit;
    int welds_broken;
    int settle_steps; /* castle_update calls so far; welds only snap once settled */
} Castle;

/* Builds g at base_pos (ground point under the castle center). The castle frame is rotated by
 * facing_yaw about +y; its front (local -z, where the wall arc stands) faces back along that yaw,
 * so pass the trebuchet's spawn yaw (spawn -> castle) to face the player. */
void castle_build(Castle *c, Physics *p, const CastleGenome *g, b3Vec3 base_pos, float facing_yaw);
/* Call after each physics step: snaps brittle leg welds that carry more than their limit, once the castle
 * has settled (the first solver steps spike while the welds start from rest). */
void castle_update(Castle *c);
/* The trunk tilted past 60 degrees or dropped by drop_win (half its bottom story, or half its leg height). */
bool castle_is_toppled(const Castle *c);
/* True when body (not part of the castle) is touching any of the castle's movable bodies. */
bool castle_touches(const Castle *c, b3BodyId body);
/* Builds g on flat ground in a scratch world and settles it for 2 s: true when the keep stands, no weld
 * snapped and no loose block has moved more than 0.3 m. */
bool castle_stands(const CastleGenome *g);

#endif
