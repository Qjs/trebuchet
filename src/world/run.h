#ifndef TREB_WORLD_RUN_H
#define TREB_WORLD_RUN_H

#include "world/castle_genome.h"
#include "world/run_tuning.h"
#include "world/trebuchet.h"

#include <stdbool.h>
#include <stdint.h>

#define TREB_ENUM_ID(id, ...) id,
typedef enum UpgradeId { TREB_UPGRADES(TREB_ENUM_ID) UPG_COUNT } UpgradeId;
typedef enum RewardId { TREB_REWARDS(TREB_ENUM_ID) REWARD_COUNT } RewardId;
#undef TREB_ENUM_ID

typedef struct UpgradeInfo {
    const char *name;
    int max_level;
    int base_cost;
    float cost_growth;
    int mass_per_level;
    const char *total_fmt; /* printf format for total_per_level * level */
    float total_per_level;
    const char *per_level; /* benefit of one level */
    const char *drawback;  /* cost of one level */
} UpgradeInfo;

typedef struct RewardInfo {
    const char *label;
    int scrap; /* per unit for STONE, CACHE and FAST */
    int score;
} RewardInfo;

extern const UpgradeInfo UPGRADES[UPG_COUNT];
extern const RewardInfo REWARDS[REWARD_COUNT];

/* Campaign: RUN_CAMPAIGN_ISLANDS islands to a finish, then optionally on as endless. Endless: no finish. */
typedef enum RunMode { RUN_CAMPAIGN, RUN_ENDLESS } RunMode;

/* A roguelite run: island progress, purse and build. Defeat ends it (run_start again). */
typedef struct Run {
    RunMode mode;
    bool campaign_cleared; /* a campaign kept going past its finish (now endless) */
    int island; /* 1-based */
    int scrap;
    int score;
    int level[UPG_COUNT];      /* levels owned per track */
    int this_visit[UPG_COUNT]; /* of those, bought during the current workshop visit (refundable) */
    uint32_t castle_seed;      /* drives castle growth for the whole run */
    CastleGenome castle;       /* the current tier's castle */
} Run;

/* What happened on the island just won; filled by the app. */
typedef struct IslandStats {
    int shots_fired;         /* stones released on this island */
    bool toppled_by_first;   /* the toppling stone was the first released */
    float topple_shot_range; /* horizontal m from the toppling stone's release point to the castle */
    float seconds;           /* simulated time from island start to the win */
    int stones_in_cargo;     /* at the win, including any loaded stone */
    int caches_found;
    bool rammed; /* the keep fell within RUN_RAM_GRACE_SECONDS of the rig touching the castle: no pay */
} IslandStats;

typedef struct RewardLine {
    RewardId id;
    int count; /* units for per-unit rewards, else 1 */
    int scrap;
    int score;
} RewardLine;

typedef enum RunBuyBlock { RUN_BUY_OK, RUN_BUY_MAX, RUN_BUY_SCRAP, RUN_BUY_MASS } RunBuyBlock;

/* A fresh run: island 1, no Scrap or upgrades, the base castle. */
void run_start(Run *r, uint32_t castle_seed, RunMode mode);
/* The island just won finishes the campaign (campaign mode, not yet cleared, island RUN_CAMPAIGN_ISLANDS). */
bool run_campaign_won(const Run *r);
/* After a campaign win: carry on as endless. */
void run_keep_going(Run *r);
/* Islands 1-2 are tier 1, 3-4 tier 2, ... (RUN_ISLANDS_PER_TIER per tier). */
int run_tier(const Run *r);
/* Reward multiplier for the current tier. */
float run_tier_multiplier(const Run *r);
/* Cost of buying level `level` (1-based) of a track. */
int run_level_cost(UpgradeId id, int level);
/* Cost of the next level, or 0 at max level. */
int run_next_cost(const Run *r, UpgradeId id);
int run_mass_used(const Run *r);
int run_mass_capacity(const Run *r);
/* Radius around the rig in which the Lens shows caches on the minimap; 0 without it. */
float run_lens_reveal(const Run *r);
RunBuyBlock run_buy_block(const Run *r, UpgradeId id);
bool run_can_buy(const Run *r, UpgradeId id);
/* Buys one more level of a track. */
bool run_buy(Run *r, UpgradeId id);
/* Undoes the latest level bought during this visit, for its full cost. Refused if it would leave the
 * build over the mass budget (removing a chassis level under a full load). */
bool run_refund(Run *r, UpgradeId id);
/* Entering the workshop: earlier purchases become permanent. */
void run_begin_visit(Run *r);
/* Advances to the next island; on the first island of a new tier the castle grows (log may be NULL). */
void run_next_island(Run *r, CastleMutationLog *log);
/* Debug: moves the run to the first island of tier, regrowing the castle along its normal lineage. */
void run_jump_to_tier(Run *r, int tier);
/* The castle the next island will have, without advancing (workshop preview). */
CastleGenome run_preview_next_castle(const Run *r, CastleMutationLog *log);
/* The base spec with every upgrade level applied. */
TrebuchetSpec run_spec(const TrebuchetSpec *base, const Run *r);
/* Pays an island win into the run (scaled by the tier multiplier); fills out with the applicable lines
 * and returns how many. A rammed island pays nothing. */
int run_award(Run *r, const IslandStats *st, RewardLine out[REWARD_COUNT]);

#endif
