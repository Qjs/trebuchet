#ifndef TREB_WORLD_CASTLE_GENOME_H
#define TREB_WORLD_CASTLE_GENOME_H

#include "world/run_tuning.h"

#include <box3d/box3d.h>
#include <stdbool.h>
#include <stdint.h>

#define TREB_MUT_ENUM(id, ...) id,
typedef enum CastleMutation { TREB_CASTLE_MUTATIONS(TREB_MUT_ENUM) MUT_COUNT } CastleMutation;
#undef TREB_MUT_ENUM

extern const char *const CASTLE_MUTATION_LABELS[MUT_COUNT];

#define CASTLE_LOG_MAX 16

/* Build geometry (not balance): see castle_build. */
#define CASTLE_PLINTH_STEP_HEIGHT 1.0f  /* m per plinth step */
#define CASTLE_PLINTH_STEP_MARGIN 1.5f  /* each lower step sticks out this much further */
#define CASTLE_WALL_GAP 6.0f            /* m between the keep (or plinth) edge and the wall arc */
#define CASTLE_WALL_HALF_X 1.0f         /* wall block half extents: along the arc, up, radial */
#define CASTLE_WALL_HALF_Y 0.75f
#define CASTLE_WALL_HALF_Z 0.5f
#define CASTLE_BUTTRESS_LEAN 0.314159f  /* 18 degrees toward the keep */
#define CASTLE_BUTTRESS_HALF_X 0.6f     /* half width along the face */
#define CASTLE_BUTTRESS_HALF_T 0.8f     /* half thickness */
#define CASTLE_BUTTRESS_LENGTH 0.65f    /* half length as a fraction of keep_half.y */

/* A run's castle. It only grows: each tier adds mutations to the previous tier's genome. */
typedef struct CastleGenome {
    b3Vec3 keep_half;    /* shaft half extents */
    b3Vec3 crown_half;   /* overhanging crown on top of the shaft */
    float shaft_density;
    float crown_density;
    int plinth_steps;    /* static stepped base under the keep */
    int wall_courses;    /* rows of the wall arc toward the spawn; 0 = no wall */
    int wall_segments;   /* blocks per row */
    int buttresses;      /* braces on the back, left and right faces, in that order */
} CastleGenome;

/* Mutations applied by one castle_genome_grow call, for display. */
typedef struct CastleMutationLog {
    CastleMutation applied[CASTLE_LOG_MAX];
    int count;
} CastleMutationLog;

/* Today's lone keep: shaft 4x12x4 m under a 6x2x6 m crown, no plinth, walls or buttresses. */
CastleGenome castle_genome_base(void);
/* Work to roll the keep (shaft + crown) over its narrowest base edge, J: M g (sqrt(e^2 + h^2) - h). */
float castle_tipping_energy(const CastleGenome *g);
/* Relative difficulty: tipping energy vs the base keep plus weighted walls, buttresses and plinth. */
float castle_difficulty(const CastleGenome *g);
/* How far a buttress's foot reaches out from the keep face, m. */
float castle_buttress_reach(const CastleGenome *g);
/* How far the top plinth step extends beyond the keep (room for buttress feet), m. */
float castle_plinth_margin(const CastleGenome *g);
/* Distance from the castle center to the plinth's outer edge (0 without a plinth), m. */
float castle_plinth_reach(const CastleGenome *g);
/* Radius of the wall arc's center line, m. */
float castle_wall_radius(const CastleGenome *g);
/* Horizontal radius the castle covers around its center, m. */
float castle_footprint(const CastleGenome *g);
/* Grows g (the genome for tier - 1) into the genome for tier, deterministic per (run_seed, tier).
 * Rejects draws at their cap, past the tier's band, or that do not stand (castle_stands). log may be NULL. */
void castle_genome_grow(CastleGenome *g, int tier, uint32_t run_seed, CastleMutationLog *log);

#endif
