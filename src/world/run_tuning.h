#ifndef TREB_WORLD_RUN_TUNING_H
#define TREB_WORLD_RUN_TUNING_H

/* Every price, number and bonus of the run economy. Edit here and rebuild; nothing else hard-codes these.
 * Keep the benefit/drawback text in step with the effect values in TREB_RUN_TUNING. */

/* X(id, name, cost, mass, benefit, drawback) */
#define TREB_UPGRADES(X)                                                                                         \
    X(UPG_COUNTERWEIGHT, "Heavy Counterweight", 55, 5, "Motor torque +30%", "Heavier, top-heavy rig")            \
    X(UPG_ARM, "Extended Arm", 40, 2, "Arm 8 -> 10 m: faster tip", "More arm inertia, taller rig")              \
    X(UPG_GEARING, "High-Speed Gearing", 35, 0, "Top speed +30%", "Drive torque -25%")                          \
    X(UPG_WHEELS, "Wide Wheels", 30, 2, "Wider track, more grip", "Steering 30 -> 24 deg")                      \
    X(UPG_LENS, "Surveyor's Lens", 30, 0, "Caches on minimap, pickup +50%", "No firing benefit")                \
    X(UPG_RACK, "Ammo Rack", 20, 3, "+3 stone capacity", "300 kg added to the chassis")

/* X(id, label, scrap, score); STONE, CACHE and FAST pay per unit (stone, cache, second under par). */
#define TREB_REWARDS(X)                                \
    X(REWARD_CLEARED, "Island cleared", 50, 1000)      \
    X(REWARD_FIRST_SHOT, "First-shot topple", 25, 500) \
    X(REWARD_LONG_SHOT, "Long shot", 15, 300)          \
    X(REWARD_FAST, "Fast completion", 20, 10)          \
    X(REWARD_STONE, "Unused stones", 5, 100)           \
    X(REWARD_CACHE, "Caches found", 10, 100)

/* X(name, type, value) */
#define TREB_RUN_TUNING(X)                     \
    X(RUN_CHASSIS_CAPACITY, int, 8)            \
    X(RUN_PAR_SECONDS, float, 180.0f)          \
    X(RUN_LONG_SHOT_METERS, float, 150.0f)     \
    X(RUN_CACHE_COUNT, int, 3)                 \
    X(RUN_CACHE_ROUTE_CLEARANCE, float, 30.0f) \
    X(RUN_LENS_REVEAL_RADIUS, float, 80.0f)    \
    X(RUN_LENS_PICKUP_SCALE, float, 1.5f)      \
    X(RUN_CW_TORQUE_SCALE, float, 1.30f)       \
    X(RUN_CW_HALF, float, 0.7f)                \
    X(RUN_ARM_LENGTH, float, 10.0f)            \
    X(RUN_GEAR_SPEED_SCALE, float, 1.30f)      \
    X(RUN_GEAR_TORQUE_SCALE, float, 0.75f)     \
    X(RUN_WIDE_WHEEL_X, float, 2.3f)           \
    X(RUN_WIDE_WHEEL_FRICTION, float, 1.5f)    \
    X(RUN_WIDE_MAX_STEER_DEG, float, 24.0f)    \
    X(RUN_RACK_CAPACITY, int, 3)               \
    X(RUN_RACK_MASS, float, 300.0f)

#define TREB_TUNING_CONST(name, type, value) static const type name = value;
TREB_RUN_TUNING(TREB_TUNING_CONST)
#undef TREB_TUNING_CONST

#endif
