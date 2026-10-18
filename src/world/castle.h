#ifndef TREB_WORLD_CASTLE_H
#define TREB_WORLD_CASTLE_H

#include "physics/physics.h"
#include "world/castle_genome.h"

#include <stdbool.h>
#include <stdint.h>

#define CASTLE_MAX_BLOCKS 64

/* One box of the castle. Several blocks may share a body (a compound piece);
 * local places the box within its body. */
typedef struct CastleBlock {
    b3BodyId body;
    b3Transform local;
    b3Vec3 half;
    b3Vec3 start_pos;
} CastleBlock;

typedef struct Castle {
    CastleBlock blocks[CASTLE_MAX_BLOCKS];
    int block_count;
    int keep_index; /* the block whose fall wins the match */
} Castle;

/* Builds g at base_pos (ground point under the castle center). The castle frame is rotated by
 * facing_yaw about +y; its front (local -z, where the wall arc stands) faces back along that yaw,
 * so pass the trebuchet's spawn yaw (spawn -> castle) to face the player. */
void castle_build(Castle *c, Physics *p, const CastleGenome *g, b3Vec3 base_pos, float facing_yaw);
/* The keep tilted past 60 degrees or dropped by half its height. */
bool castle_is_toppled(const Castle *c);
/* Builds g on flat ground in a scratch world and settles it for 2 s: true when the keep stands and
 * no loose block has moved more than 0.3 m. */
bool castle_stands(const CastleGenome *g);

#endif
