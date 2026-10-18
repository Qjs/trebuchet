#ifndef TREB_WORLD_RUN_H
#define TREB_WORLD_RUN_H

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
    int cost;
    int mass;
    const char *benefit;
    const char *drawback;
} UpgradeInfo;

typedef struct RewardInfo {
    const char *label;
    int scrap; /* per unit for STONE, CACHE and FAST */
    int score;
} RewardInfo;

extern const UpgradeInfo UPGRADES[UPG_COUNT];
extern const RewardInfo REWARDS[REWARD_COUNT];

/* A roguelite run: island progress, purse and build. Defeat ends it (run_start again). */
typedef struct Run {
    int island; /* 1-based */
    int scrap;
    int score;
    uint32_t owned;      /* bit per UpgradeId, permanent for the run */
    uint32_t this_visit; /* bought during the current workshop visit; refundable */
} Run;

/* What happened on the island just won; filled by the app. */
typedef struct IslandStats {
    int shots_fired;         /* stones released on this island */
    bool toppled_by_first;   /* the toppling stone was the first released */
    float topple_shot_range; /* horizontal m from the toppling stone's release point to the castle */
    float seconds;           /* simulated time from island start to the win */
    int stones_in_cargo;     /* at the win, including any loaded stone */
    int caches_found;
} IslandStats;

typedef struct RewardLine {
    RewardId id;
    int count; /* units for per-unit rewards, else 1 */
    int scrap;
    int score;
} RewardLine;

typedef enum RunBuyBlock { RUN_BUY_OK, RUN_BUY_OWNED, RUN_BUY_SCRAP, RUN_BUY_MASS } RunBuyBlock;

void run_start(Run *r);
int run_mass_used(const Run *r);
bool run_owns(const Run *r, UpgradeId id);
RunBuyBlock run_buy_block(const Run *r, UpgradeId id);
bool run_can_buy(const Run *r, UpgradeId id);
bool run_buy(Run *r, UpgradeId id);
/* Undoes a purchase made during this visit for its full cost. */
bool run_refund(Run *r, UpgradeId id);
/* Entering the workshop: earlier purchases become permanent. */
void run_begin_visit(Run *r);
void run_next_island(Run *r);
/* The base spec with every owned upgrade applied. */
TrebuchetSpec run_spec(const TrebuchetSpec *base, uint32_t owned);
/* Pays an island win into the run; fills out with the applicable lines and returns how many. */
int run_award(Run *r, const IslandStats *st, RewardLine out[REWARD_COUNT]);

#endif
