#include "world/run.h"

#include <math.h>

#define TREB_UPGRADE_INFO(id, name, max_level, base_cost, growth, mass, total_fmt, total_per_level, per_level, drawback) \
    {name, max_level, base_cost, growth, mass, total_fmt, total_per_level, per_level, drawback},
const UpgradeInfo UPGRADES[UPG_COUNT] = {TREB_UPGRADES(TREB_UPGRADE_INFO)};
#undef TREB_UPGRADE_INFO

#define TREB_REWARD_INFO(id, label, scrap, score) {label, scrap, score},
const RewardInfo REWARDS[REWARD_COUNT] = {TREB_REWARDS(TREB_REWARD_INFO)};
#undef TREB_REWARD_INFO

void run_start(Run *r, uint32_t castle_seed, RunMode mode) {
    *r = (Run){.mode = mode, .island = 1, .castle_seed = castle_seed, .castle = castle_genome_base()};
}

bool run_campaign_won(const Run *r) {
    return r->mode == RUN_CAMPAIGN && !r->campaign_cleared && r->island == RUN_CAMPAIGN_ISLANDS;
}

void run_keep_going(Run *r) {
    r->mode = RUN_ENDLESS;
    r->campaign_cleared = true;
}

static int tier_of(int island) {
    return (island - 1) / RUN_ISLANDS_PER_TIER + 1;
}

int run_tier(const Run *r) {
    return tier_of(r->island);
}

float run_tier_multiplier(const Run *r) {
    return 1.0f + RUN_TIER_REWARD_STEP * (float)(run_tier(r) - 1);
}

int run_level_cost(UpgradeId id, int level) {
    const UpgradeInfo *u = &UPGRADES[id];
    float raw = (float)u->base_cost * powf(u->cost_growth, (float)(level - 1));
    return 5 * (int)lroundf(raw / 5.0f);
}

int run_next_cost(const Run *r, UpgradeId id) {
    return r->level[id] >= UPGRADES[id].max_level ? 0 : run_level_cost(id, r->level[id] + 1);
}

int run_mass_used(const Run *r) {
    int mass = 0;
    for (int i = 0; i < UPG_COUNT; ++i) {
        mass += r->level[i] * UPGRADES[i].mass_per_level;
    }
    return mass;
}

int run_mass_capacity(const Run *r) {
    return RUN_CHASSIS_CAPACITY + r->level[UPG_CHASSIS] * RUN_CHASSIS_CAPACITY_PER_LEVEL;
}

float run_lens_reveal(const Run *r) {
    return (float)r->level[UPG_LENS] * RUN_LENS_REVEAL_PER_LEVEL;
}

RunBuyBlock run_buy_block(const Run *r, UpgradeId id) {
    if (r->level[id] >= UPGRADES[id].max_level) {
        return RUN_BUY_MAX;
    }
    if (r->scrap < run_next_cost(r, id)) {
        return RUN_BUY_SCRAP;
    }
    if (run_mass_used(r) + UPGRADES[id].mass_per_level > run_mass_capacity(r)) {
        return RUN_BUY_MASS;
    }
    return RUN_BUY_OK;
}

bool run_can_buy(const Run *r, UpgradeId id) {
    return run_buy_block(r, id) == RUN_BUY_OK;
}

bool run_buy(Run *r, UpgradeId id) {
    if (!run_can_buy(r, id)) {
        return false;
    }
    r->scrap -= run_next_cost(r, id);
    ++r->level[id];
    ++r->this_visit[id];
    return true;
}

bool run_refund(Run *r, UpgradeId id) {
    if (r->this_visit[id] <= 0) {
        return false;
    }
    Run after = *r;
    --after.level[id];
    --after.this_visit[id];
    if (run_mass_used(&after) > run_mass_capacity(&after)) {
        return false;
    }
    after.scrap += run_level_cost(id, r->level[id]);
    *r = after;
    return true;
}

void run_begin_visit(Run *r) {
    for (int i = 0; i < UPG_COUNT; ++i) {
        r->this_visit[i] = 0;
    }
}

CastleGenome run_preview_next_castle(const Run *r, CastleMutationLog *log) {
    CastleGenome g = r->castle;
    int next = tier_of(r->island + 1);
    if (next != run_tier(r)) {
        castle_genome_grow(&g, next, r->castle_seed, log);
    } else if (log) {
        log->count = 0;
    }
    return g;
}

void run_jump_to_tier(Run *r, int tier) {
    tier = tier < 1 ? 1 : tier;
    r->castle = castle_genome_base();
    for (int t = 2; t <= tier; ++t) {
        castle_genome_grow(&r->castle, t, r->castle_seed, NULL);
    }
    r->island = (tier - 1) * RUN_ISLANDS_PER_TIER + 1;
}

void run_next_island(Run *r, CastleMutationLog *log) {
    r->castle = run_preview_next_castle(r, log);
    ++r->island;
}

TrebuchetSpec run_spec(const TrebuchetSpec *base, const Run *r) {
    TrebuchetSpec s = *base;
    float cw = (float)r->level[UPG_COUNTERWEIGHT];
    s.motor_torque *= 1.0f + RUN_CW_TORQUE_PER_LEVEL * cw;
    s.counterweight_half += RUN_CW_HALF_PER_LEVEL * cw;
    s.arm_length += RUN_ARM_PER_LEVEL * (float)r->level[UPG_ARM];
    float gear = (float)r->level[UPG_GEARING];
    s.max_wheel_speed *= 1.0f + RUN_GEAR_SPEED_PER_LEVEL * gear;
    s.drive_torque *= 1.0f - RUN_GEAR_TORQUE_PER_LEVEL * gear;
    float wheels = (float)r->level[UPG_WHEELS];
    s.wheel_x += RUN_WHEEL_X_PER_LEVEL * wheels;
    s.wheel_friction += RUN_WHEEL_FRICTION_PER_LEVEL * wheels;
    s.max_steer -= TREB_DEG(RUN_WHEEL_STEER_DEG_PER_LEVEL) * wheels;
    s.cargo_capacity += RUN_RACK_SLOTS_PER_LEVEL * r->level[UPG_RACK];
    s.extra_chassis_mass += RUN_RACK_MASS_PER_LEVEL * (float)r->level[UPG_RACK] +
                            RUN_CHASSIS_MASS_PER_LEVEL * (float)r->level[UPG_CHASSIS];
    s.pickup_radius *= 1.0f + RUN_LENS_PICKUP_PER_LEVEL * (float)r->level[UPG_LENS];
    return s;
}

static int scaled(const Run *r, int v) {
    return (int)lroundf((float)v * run_tier_multiplier(r));
}

static int add_line(Run *r, RewardLine *out, int n, RewardId id, int count, int score) {
    out[n] = (RewardLine){id, count, scaled(r, REWARDS[id].scrap * count), scaled(r, score)};
    r->scrap += out[n].scrap;
    r->score += out[n].score;
    return n + 1;
}

int run_award(Run *r, const IslandStats *st, RewardLine out[REWARD_COUNT]) {
    if (st->rammed) {
        return 0; /* pushed over, not shot down */
    }
    int n = add_line(r, out, 0, REWARD_CLEARED, 1, REWARDS[REWARD_CLEARED].score);
    if (st->toppled_by_first) {
        n = add_line(r, out, n, REWARD_FIRST_SHOT, 1, REWARDS[REWARD_FIRST_SHOT].score);
    }
    if (st->shots_fired > 0 && st->topple_shot_range >= RUN_LONG_SHOT_METERS) {
        n = add_line(r, out, n, REWARD_LONG_SHOT, 1, REWARDS[REWARD_LONG_SHOT].score);
    }
    if (st->seconds <= RUN_PAR_SECONDS) {
        /* Scrap is a flat bonus; score pays per whole second under par. */
        int under = (int)floorf(RUN_PAR_SECONDS - st->seconds);
        n = add_line(r, out, n, REWARD_FAST, 1, REWARDS[REWARD_FAST].score * under);
    }
    if (st->stones_in_cargo > 0) {
        n = add_line(r, out, n, REWARD_STONE, st->stones_in_cargo, REWARDS[REWARD_STONE].score * st->stones_in_cargo);
    }
    if (st->caches_found > 0) {
        n = add_line(r, out, n, REWARD_CACHE, st->caches_found, REWARDS[REWARD_CACHE].score * st->caches_found);
    }
    return n;
}
