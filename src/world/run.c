#include "world/run.h"

#include <math.h>

#define TREB_UPGRADE_INFO(id, name, cost, mass, benefit, drawback) {name, cost, mass, benefit, drawback},
const UpgradeInfo UPGRADES[UPG_COUNT] = {TREB_UPGRADES(TREB_UPGRADE_INFO)};
#undef TREB_UPGRADE_INFO

#define TREB_REWARD_INFO(id, label, scrap, score) {label, scrap, score},
const RewardInfo REWARDS[REWARD_COUNT] = {TREB_REWARDS(TREB_REWARD_INFO)};
#undef TREB_REWARD_INFO

static uint32_t bit(UpgradeId id) {
    return 1u << (unsigned)id;
}

void run_start(Run *r) {
    *r = (Run){.island = 1};
}

int run_mass_used(const Run *r) {
    int mass = 0;
    for (int i = 0; i < UPG_COUNT; ++i) {
        if (r->owned & bit((UpgradeId)i)) {
            mass += UPGRADES[i].mass;
        }
    }
    return mass;
}

bool run_owns(const Run *r, UpgradeId id) {
    return (r->owned & bit(id)) != 0;
}

RunBuyBlock run_buy_block(const Run *r, UpgradeId id) {
    if (run_owns(r, id)) {
        return RUN_BUY_OWNED;
    }
    if (r->scrap < UPGRADES[id].cost) {
        return RUN_BUY_SCRAP;
    }
    if (run_mass_used(r) + UPGRADES[id].mass > RUN_CHASSIS_CAPACITY) {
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
    r->scrap -= UPGRADES[id].cost;
    r->owned |= bit(id);
    r->this_visit |= bit(id);
    return true;
}

bool run_refund(Run *r, UpgradeId id) {
    if (!(r->this_visit & bit(id))) {
        return false;
    }
    r->scrap += UPGRADES[id].cost;
    r->owned &= ~bit(id);
    r->this_visit &= ~bit(id);
    return true;
}

void run_begin_visit(Run *r) {
    r->this_visit = 0;
}

void run_next_island(Run *r) {
    ++r->island;
}

TrebuchetSpec run_spec(const TrebuchetSpec *base, uint32_t owned) {
    TrebuchetSpec s = *base;
    if (owned & bit(UPG_COUNTERWEIGHT)) {
        s.motor_torque *= RUN_CW_TORQUE_SCALE;
        s.counterweight_half = RUN_CW_HALF;
    }
    if (owned & bit(UPG_ARM)) {
        s.arm_length = RUN_ARM_LENGTH;
    }
    if (owned & bit(UPG_GEARING)) {
        s.max_wheel_speed *= RUN_GEAR_SPEED_SCALE;
        s.drive_torque *= RUN_GEAR_TORQUE_SCALE;
    }
    if (owned & bit(UPG_WHEELS)) {
        s.wheel_x = RUN_WIDE_WHEEL_X;
        s.wheel_friction = RUN_WIDE_WHEEL_FRICTION;
        s.max_steer = TREB_DEG(RUN_WIDE_MAX_STEER_DEG);
    }
    if (owned & bit(UPG_LENS)) {
        s.pickup_radius *= RUN_LENS_PICKUP_SCALE;
    }
    if (owned & bit(UPG_RACK)) {
        s.cargo_capacity += RUN_RACK_CAPACITY;
        s.extra_chassis_mass += RUN_RACK_MASS;
    }
    return s;
}

static int add_line(Run *r, RewardLine *out, int n, RewardId id, int count, int score) {
    out[n] = (RewardLine){id, count, REWARDS[id].scrap * count, score};
    r->scrap += out[n].scrap;
    r->score += out[n].score;
    return n + 1;
}

int run_award(Run *r, const IslandStats *st, RewardLine out[REWARD_COUNT]) {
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
        out[n] = (RewardLine){REWARD_FAST, 1, REWARDS[REWARD_FAST].scrap, REWARDS[REWARD_FAST].score * under};
        r->scrap += out[n].scrap;
        r->score += out[n].score;
        ++n;
    }
    if (st->stones_in_cargo > 0) {
        n = add_line(r, out, n, REWARD_STONE, st->stones_in_cargo, REWARDS[REWARD_STONE].score * st->stones_in_cargo);
    }
    if (st->caches_found > 0) {
        n = add_line(r, out, n, REWARD_CACHE, st->caches_found, REWARDS[REWARD_CACHE].score * st->caches_found);
    }
    return n;
}
