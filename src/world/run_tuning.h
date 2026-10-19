#ifndef TREB_WORLD_RUN_TUNING_H
#define TREB_WORLD_RUN_TUNING_H

/* Every price, number and bonus of the run economy. Edit here and rebuild; nothing else hard-codes these.
 * Keep the benefit/drawback text in step with the effect values in TREB_RUN_TUNING. */

/* Each upgrade is a track bought one level at a time. Level k (1-based) costs
 * base_cost * cost_growth^(k-1), rounded to 5. Each level adds mass_per_level to the equipment budget.
 * The card shows total_fmt with total_per_level * level (keep it in step with the effect values below).
 * X(id, name, max_level, base_cost, cost_growth, mass_per_level, total_fmt, total_per_level, per_level, drawback) */
#define TREB_UPGRADES(X)                                                                                              \
    X(UPG_COUNTERWEIGHT, "Counterweight", 6, 90, 1.5f, 1, "Torque +%.0f%%", 10.0f, "Motor torque +10%",              \
      "Counterweight +0.05 m")                                                                                        \
    X(UPG_ARM, "Long Arm", 5, 100, 1.6f, 1, "Arm +%.1f m", 0.5f, "Arm +0.5 m", "More inertia, taller rig")            \
    X(UPG_GEARING, "Gearing", 5, 70, 1.5f, 0, "Speed +%.0f%%", 10.0f, "Top speed +10%", "Drive torque -8%")           \
    X(UPG_WHEELS, "Wide Wheels", 4, 60, 1.5f, 1, "Track +%.2f m", 0.15f, "Track +0.15 m, grip +0.1", "Steering -2 deg") \
    X(UPG_RACK, "Ammo Slot", 6, 50, 1.4f, 1, "+%.0f stone slots", 1.0f, "Stone slots +1", "Chassis +100 kg")    \
    X(UPG_LENS, "Surveyor's Lens", 3, 60, 1.6f, 0, "Pickup +%.0f%%", 20.0f, "Pickup +20%, caches +40 m",             \
      "No firing benefit")                                                                                            \
    X(UPG_CHASSIS, "Reinforced Chassis", 4, 120, 1.6f, 0, "Budget +%.0f", 3.0f, "Mass budget +3",                    \
      "Chassis +150 kg")

/* X(id, label, scrap, score); STONE, CACHE and FAST pay per unit (stone, cache, second under par). */
#define TREB_REWARDS(X)                                \
    X(REWARD_CLEARED, "Island cleared", 50, 1000)      \
    X(REWARD_FIRST_SHOT, "First-shot topple", 25, 500) \
    X(REWARD_LONG_SHOT, "Long shot", 15, 300)          \
    X(REWARD_FAST, "Fast completion", 20, 10)          \
    X(REWARD_STONE, "Unused stones", 5, 100)           \
    X(REWARD_CACHE, "Caches found", 10, 100)

/* X(name, type, value); *_PER_LEVEL values are multiplied by the upgrade's level. */
#define TREB_RUN_TUNING(X)                            \
    X(RUN_CHASSIS_CAPACITY, int, 8)                   \
    X(RUN_PAR_SECONDS, float, 180.0f)                 \
    X(RUN_LONG_SHOT_METERS, float, 150.0f)            \
    X(RUN_RAM_GRACE_SECONDS, float, 8.0f)             \
    X(RUN_CACHE_COUNT, int, 3)                        \
    X(RUN_CACHE_ROUTE_CLEARANCE, float, 30.0f)        \
    X(RUN_CW_TORQUE_PER_LEVEL, float, 0.10f)          \
    X(RUN_CW_HALF_PER_LEVEL, float, 0.05f)            \
    X(RUN_ARM_PER_LEVEL, float, 0.5f)                 \
    X(RUN_GEAR_SPEED_PER_LEVEL, float, 0.10f)         \
    X(RUN_GEAR_TORQUE_PER_LEVEL, float, 0.08f)        \
    X(RUN_WHEEL_X_PER_LEVEL, float, 0.15f)            \
    X(RUN_WHEEL_FRICTION_PER_LEVEL, float, 0.1f)      \
    X(RUN_WHEEL_STEER_DEG_PER_LEVEL, float, 2.0f)     \
    X(RUN_RACK_SLOTS_PER_LEVEL, int, 1)               \
    X(RUN_RACK_MASS_PER_LEVEL, float, 100.0f)         \
    X(RUN_LENS_PICKUP_PER_LEVEL, float, 0.20f)        \
    X(RUN_LENS_REVEAL_PER_LEVEL, float, 40.0f)        \
    X(RUN_CHASSIS_CAPACITY_PER_LEVEL, int, 3)         \
    X(RUN_CHASSIS_MASS_PER_LEVEL, float, 150.0f)

/* Castle growth, per tier (one tier per island):
 *   1. spectacle: CASTLE_SPECTACLE_BASE visible changes, one more every CASTLE_SPECTACLE_EVERY tiers up to
 *      CASTLE_SPECTACLE_MAX. The first is always FLAIR (something that sticks out or dangles); the rest are
 *      FLAIR with chance CASTLE_FLAIR_SHARE, else ANATOMY;
 *   2. the front wall gains CASTLE_WALL_COURSES_MIN..MAX courses;
 *   3. STRENGTH draws until the tier's difficulty band is reached.
 * At most CASTLE_MUTATIONS_PER_TIER in all. Weight 0 keeps a mutation out of the random draws.
 * X(id, label, weight, kind) */
#define TREB_CASTLE_MUTATIONS(X)                           \
    X(MUT_EXTRA_STORY, "Extra story", 3, ANATOMY)          \
    X(MUT_LEGS, "Legs", 3, ANATOMY)                        \
    X(MUT_LONG_LEGS, "Longer legs", 2, ANATOMY)            \
    X(MUT_WIDE_STANCE, "Wider stance", 1, ANATOMY)         \
    X(MUT_BRITTLE_LEGS, "Brittle legs", 1, ANATOMY)        \
    X(MUT_ARM_PAIR, "Arm pair", 3, FLAIR)                  \
    X(MUT_LOPSIDED_ARM, "Lopsided arm", 2, FLAIR)          \
    X(MUT_LONGER_ARM, "Longer arm", 2, FLAIR)              \
    X(MUT_BRANCH_ARM, "Branching arm", 3, FLAIR)           \
    X(MUT_COUNTERWEIGHT, "Counterweight", 3, FLAIR)        \
    X(MUT_PENDULUM, "Pendulum", 3, FLAIR)                  \
    X(MUT_PENDULUM_LINK, "Pendulum chain", 2, FLAIR)       \
    X(MUT_BRIDGE, "Bridge and turret", 2, FLAIR)           \
    X(MUT_WIDEN, "Wider keep", 3, STRENGTH)                \
    X(MUT_HEAVY_CROWN, "Heavier crown", 2, STRENGTH)       \
    X(MUT_HEAVY_SHAFT, "Heavier shaft", 2, STRENGTH)       \
    X(MUT_PLINTH, "Plinth step", 1, STRENGTH)              \
    X(MUT_WALL_COURSE, "Wall course", 0, STRENGTH)         \
    X(MUT_WALL_SEGMENT, "Wider wall", 1, STRENGTH)         \
    X(MUT_BUTTRESS, "Buttress", 1, STRENGTH)

/* X(name, type, value): tiers, the difficulty curve, mutation steps and caps.
 * Tier t's band: D in [1 + BAND_LO (t - 1), that + BAND_WIDTH]; keep BAND_WIDTH < BAND_LO so bands never overlap. */
#define TREB_CASTLE_TUNING(X)                     \
    X(RUN_ISLANDS_PER_TIER, int, 1)               \
    X(RUN_CAMPAIGN_ISLANDS, int, 12)              \
    X(RUN_TIER_REWARD_STEP, float, 0.25f)         \
    X(CASTLE_BAND_LO, float, 0.25f)               \
    X(CASTLE_BAND_WIDTH, float, 0.2f)             \
    X(CASTLE_W_WALL, float, 0.012f)               \
    X(CASTLE_W_BUTTRESS, float, 0.35f)            \
    X(CASTLE_W_PLINTH, float, 0.25f)              \
    X(CASTLE_W_PENDULUM, float, 0.2f)             \
    X(CASTLE_W_BRIDGE, float, 0.1f)               \
    X(CASTLE_W_BRITTLE, float, -0.4f)             \
    X(CASTLE_GROW_ATTEMPTS, int, 96)              \
    X(CASTLE_SPECTACLE_BASE, int, 2)              \
    X(CASTLE_SPECTACLE_EVERY, int, 3)             \
    X(CASTLE_SPECTACLE_MAX, int, 5)               \
    X(CASTLE_FLAIR_SHARE, float, 0.7f)            \
    X(CASTLE_WALL_COURSES_MIN, int, 1)            \
    X(CASTLE_WALL_COURSES_MAX, int, 2)            \
    X(CASTLE_MUTATIONS_PER_TIER, int, 12)         \
    X(CASTLE_STORY_TAPER, float, 0.85f)           \
    X(CASTLE_STORY_HALF_HEIGHT, float, 2.0f)      \
    X(CASTLE_WIDEN_SCALE, float, 1.1f)            \
    X(CASTLE_MAX_KEEP_HALF, float, 4.5f)          \
    X(CASTLE_DENSITY_SCALE, float, 1.25f)         \
    X(CASTLE_MAX_CROWN_DENSITY, float, 16.0f)     \
    X(CASTLE_MAX_SHAFT_DENSITY, float, 10.0f)     \
    X(CASTLE_LEG_LENGTH, float, 4.0f)             \
    X(CASTLE_LEG_STEP, float, 1.0f)               \
    X(CASTLE_MAX_LEG_LENGTH, float, 7.0f)         \
    X(CASTLE_LEG_SPLAY_DEG, float, 25.0f)         \
    X(CASTLE_SPLAY_STEP_DEG, float, 5.0f)         \
    X(CASTLE_MAX_SPLAY_DEG, float, 35.0f)         \
    X(CASTLE_ARM_LENGTH, float, 3.0f)             \
    X(CASTLE_ARM_STEP, float, 1.5f)               \
    X(CASTLE_MAX_ARM_LENGTH, float, 10.0f)        \
    X(CASTLE_CW_MASS, float, 50.0f)               \
    X(CASTLE_BRITTLE_FACTOR, float, 10.0f)        \
    X(CASTLE_BRIDGE_SPAN, float, 6.0f)            \
    X(CASTLE_BRIDGE_MAX_HEIGHT, float, 14.0f)     \
    X(CASTLE_MAX_PLINTH, int, 2)                  \
    X(CASTLE_MAX_COURSES, int, 12)                \
    X(CASTLE_MAX_SEGMENTS, int, 9)                \
    X(CASTLE_FIRST_SEGMENTS, int, 5)              \
    X(CASTLE_MAX_BUTTRESSES, int, 3)

#define TREB_TUNING_CONST(name, type, value) static const type name = value;
TREB_RUN_TUNING(TREB_TUNING_CONST)
TREB_CASTLE_TUNING(TREB_TUNING_CONST)
#undef TREB_TUNING_CONST

#endif
