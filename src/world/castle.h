#ifndef TREB_WORLD_CASTLE_H
#define TREB_WORLD_CASTLE_H

#include "physics/physics.h"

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

/* base_pos: ground point under the castle center. seed is reserved for future layouts. */
void castle_build(Castle *c, Physics *p, uint32_t seed, b3Vec3 base_pos);
bool castle_is_toppled(const Castle *c);

#endif
