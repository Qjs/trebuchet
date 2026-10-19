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
#define CASTLE_MAX_STORIES 6
#define CASTLE_MAX_ARMS 16
#define CASTLE_MAX_LEGS 4
#define CASTLE_MAX_BRIDGES 3
#define CASTLE_MAX_LINKS 3

/* Build geometry (not balance): see castle_build. */
#define CASTLE_PLINTH_STEP_HEIGHT 1.0f  /* m per plinth step */
#define CASTLE_PLINTH_STEP_MARGIN 1.5f  /* each lower step sticks out this much further */
#define CASTLE_WALL_GAP 6.0f            /* m between the keep's reach and the wall arc */
#define CASTLE_WALL_HALF_X 1.0f         /* wall block half extents: along the arc, up, radial */
#define CASTLE_WALL_HALF_Y 0.75f
#define CASTLE_WALL_HALF_Z 0.5f
#define CASTLE_BUTTRESS_LEAN 0.314159f  /* 18 degrees toward the keep */
#define CASTLE_BUTTRESS_HALF_X 0.6f     /* half width along the face */
#define CASTLE_BUTTRESS_HALF_T 0.8f     /* half thickness */
#define CASTLE_BUTTRESS_LENGTH 0.65f    /* half length as a fraction of the bottom story's half height */
#define CASTLE_LEG_HALF 0.55f           /* leg cross-section half extent */
#define CASTLE_LEG_ATTACH 0.9f          /* leg roots at this fraction of the bottom story's narrower half */
#define CASTLE_ARM_HALF 0.4f            /* arm beam cross-section half extent */
#define CASTLE_CW_HALF 0.85f            /* counterweight cube half extent */
#define CASTLE_PENDULUM_LINK 2.0f       /* m from the arm tip to the top of a hanging counterweight */
#define CASTLE_CHAIN_LINK 1.2f          /* m, each further link of a pendulum chain */
#define CASTLE_PART_DENSITY 20.0f       /* legs: heavy enough that welded legs stay stable */
#define CASTLE_ARM_DENSITY 6.0f         /* arm beams and pendulum rods: mostly for show */
#define CASTLE_BRANCH_LENGTH 2.5f       /* m, a new branch off an arm's tip */
#define CASTLE_TURRET_HALF 1.0f         /* bridge turret: a stack of 2 m cubes */
#define CASTLE_DECK_HALF_W 0.8f         /* bridge deck half width */
#define CASTLE_DECK_HALF_T 0.15f        /* bridge deck half thickness */

typedef struct CastleStory {
    b3Vec3 half;
    float density;
} CastleStory;

typedef struct CastleArm {
    int story;     /* the story it sticks out of (a branch: its parent's) */
    float yaw;     /* castle frame: 0 = back (+z), pi/2 = +x; the front (-z) faces the spawn */
    float length;  /* m beyond the story face (a branch: beyond its parent's tip) */
    float cw_mass; /* counterweight at the tip, kg; 0 = none */
    bool pendulum; /* the counterweight swings on a link instead of being rigid */
    int extra_links; /* pendulum chain links beyond the first */
    int branch_of;   /* 0 = sticks out of the trunk, else 1 + index of the (earlier) arm it branches from */
} CastleArm;

/* A loose-block turret standing out beyond a trunk arm, linked to the arm's tip by a deck hinged there
 * and resting on the turret's top. */
typedef struct CastleBridge {
    int arm;
} CastleBridge;

/* A run's castle. It only grows: each tier adds mutations to the previous tier's genome.
 * The keep ("trunk") is stories + crown + arms + rigid counterweights + (non-brittle) legs, one body. */
typedef struct CastleGenome {
    CastleStory stories[CASTLE_MAX_STORIES]; /* bottom first */
    int story_count;
    b3Vec3 crown_half; /* overhanging crown on the top story */
    float crown_density;
    int legs;          /* 0 = solid foot, else 3 or 4 */
    float leg_length;
    float leg_splay;   /* rad out from vertical */
    bool brittle_legs; /* legs are welded on and snap under load */
    CastleArm arms[CASTLE_MAX_ARMS];
    int arm_count;
    CastleBridge bridges[CASTLE_MAX_BRIDGES];
    int bridge_count;
    int plinth_steps;  /* outworks: static stepped base */
    int wall_courses;  /* rows of the wall arc toward the spawn; 0 = no wall */
    int wall_segments; /* blocks per row */
    int buttresses;    /* braces on the back, left and right faces (solid foot only) */
} CastleGenome;

/* Mutations applied by one castle_genome_grow call, for display. */
typedef struct CastleMutationLog {
    CastleMutation applied[CASTLE_LOG_MAX];
    int count;
} CastleMutationLog;

/* Today's lone keep: one 4x12x4 m story under a 6x2x6 m crown, no legs, arms or outworks. */
CastleGenome castle_genome_base(void);

/* ---- Keep geometry, castle frame: origin at the center of the footing (ground or plinth top) ---- */
/* Height of the trunk's bottom above the footing (the legs' vertical reach; 0 without legs). */
float castle_trunk_lift(const CastleGenome *g);
/* Center height of story k above the footing. */
float castle_story_y(const CastleGenome *g, int k);
/* Leg i's root (on the trunk's bottom) and tip (on the footing). */
void castle_leg_ends(const CastleGenome *g, int i, b3Vec3 *root, b3Vec3 *tip);
/* Distance from the story's center to its face along an arm's yaw. */
float castle_arm_root(const CastleGenome *g, const CastleArm *arm);
/* The arm's tip at its story's center height. */
b3Vec3 castle_arm_tip(const CastleGenome *g, const CastleArm *arm);
/* Where the arm's beam starts (story face, or its parent's tip) and ends. */
void castle_arm_ends(const CastleGenome *g, const CastleArm *arm, b3Vec3 *start, b3Vec3 *tip);
/* Bridge b's turret: center of its bottom block, relative to the footing like the keep (it stands on the
 * ground beyond the plinth, so y = CASTLE_TURRET_HALF - plinth height), and how many blocks it stacks. */
void castle_bridge_turret(const CastleGenome *g, int b, b3Vec3 *base, int *blocks);
/* Total keep mass and center of mass (pendulums counted at their arm tip). */
void castle_keep_mass(const CastleGenome *g, float *mass, b3Vec3 *com);
/* Distance from the center of mass (seen from above) to the nearest support edge; <= 0 cannot stand. */
float castle_support_margin(const CastleGenome *g);

/* Work to roll the keep over its nearest support edge, J: M g (sqrt(d^2 + h^2) - h); 0 if it cannot stand. */
float castle_tipping_energy(const CastleGenome *g);
/* Relative difficulty: tipping energy vs the base keep plus weighted outworks, pendulums and brittle legs. */
float castle_difficulty(const CastleGenome *g);

/* How far a buttress's foot reaches out from the keep face, m. */
float castle_buttress_reach(const CastleGenome *g);
/* How far the top plinth step extends beyond the bottom story (room for buttress and leg feet), m. */
float castle_plinth_margin(const CastleGenome *g);
/* Distance from the castle center to the plinth's outer edge (0 without a plinth), m. */
float castle_plinth_reach(const CastleGenome *g);
/* Radius of the wall arc's center line, m. */
float castle_wall_radius(const CastleGenome *g);
/* Horizontal radius the castle covers around its center, m. */
float castle_footprint(const CastleGenome *g);

/* Grows g (the genome for tier - 1) into the genome for tier, deterministic per (run_seed, tier):
 * 1..CASTLE_MUTATIONS_PER_TIER mutations, stopping once the tier's band is reached. Rejects draws at
 * their cap, past the band, below the tier's starting difficulty, that cannot stand, or that fail
 * castle_stands. log may be NULL. */
void castle_genome_grow(CastleGenome *g, int tier, uint32_t run_seed, CastleMutationLog *log);

#endif
