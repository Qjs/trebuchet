#ifndef TREB_WORLD_TREBUCHET_H
#define TREB_WORLD_TREBUCHET_H

#include "physics/physics.h"

#include <stdbool.h>

#define TREB_MAX_PARTS 24
#define TREB_DEG(d) ((d) * (B3_PI / 180.0f))
#define TREB_ARM_REST TREB_DEG(-30.0f)
#define TREB_RELEASE_MIN TREB_DEG(15.0f)
#define TREB_RELEASE_MAX TREB_DEG(75.0f)
#define TREB_WHEEL_MOUNT_Y (-0.3f)        /* chassis-local y of each wheel joint anchor, m */
#define TREB_SUNK_MARGIN 0.5f             /* chassis is sunk this far above kill_y: a rig on the seabed rests ~1 m above it */
#define TREB_SUSPENSION_TRAVEL 0.25f      /* suspension limits are +/- this about the mount, m */
#define TREB_LEG_DEPLOY_SECONDS 0.6f      /* outrigger legs swing fully down (or up) in this time */

/* Tunables. Milestone 2 upgrades modify this struct. */
typedef struct TrebuchetSpec {
    float arm_length;    /* m; the throwing side is 0.75 * arm_length */
    float motor_torque;  /* N*m, arm motor */
    float max_arm_speed; /* rad/s at power 1.0 */
    float stone_density; /* kg/m^3 */
    int cargo_capacity;  /* stones the cargo holds */
    float pickup_radius; /* m, stone pickup range */
    float counterweight_half; /* m, counterweight cube half extent (arm density) */
    float drive_torque;       /* N*m per rear wheel */
    float max_wheel_speed;    /* rad/s */
    float wheel_x;            /* m, wheel mount distance from the centerline */
    float wheel_friction;
    float max_steer;          /* rad, front wheel steering limit */
    float extra_chassis_mass; /* kg, a rack box on the rear deck when > 0 */
} TrebuchetSpec;

typedef struct TrebuchetInput {
    float throttle;      /* -1..1, ignored while braced */
    float steer;         /* -1..1, >0 turns left (+X when facing +Z) */
    bool brace;          /* lock wheels and deploy the outrigger legs */
    float aim_yaw_nudge; /* -1..1, rotates the braced rig, >0 turns left */
} TrebuchetInput;

typedef enum ArmState { ARM_COCKED, ARM_SWINGING, ARM_RESETTING } ArmState;

typedef enum TrebPartKind { TREB_PART_BOX, TREB_PART_WHEEL } TrebPartKind;

/* One renderable piece: draw mesh(kind) scaled by half, transformed by local, then by body. */
typedef struct TrebPart {
    b3BodyId body;
    TrebPartKind kind;
    b3Transform local;
    b3Vec3 half;
} TrebPart;

typedef struct Trebuchet {
    TrebuchetSpec spec;
    b3WorldId world;
    b3BodyId chassis;
    b3BodyId wheels[4]; /* 0,1 front (+z); 2,3 rear */
    b3BodyId arm;
    b3BodyId stone;     /* null when no stone exists */
    b3JointId wheel_joints[4];
    b3JointId arm_joint;
    b3JointId stone_weld;
    TrebPart parts[TREB_MAX_PARTS];
    int part_count;
    int leg_part;     /* first of 8 visual-only leg parts: 4 legs, then 4 foot pads */
    b3Transform rel_wheel[4]; /* build-time poses relative to the chassis, for trebuchet_reset_pose */
    b3Transform rel_arm;
    float leg_deploy; /* 0 stowed .. 1 planted; wheels stay locked while > 0 */
    ArmState arm_state;
    float release_angle; /* arm joint angle at which the stone lets go */
    bool braced;
    bool stone_loaded;    /* stone welded to the arm */
    bool stone_in_flight; /* stone released and still alive */
    bool just_released;   /* true only for the update in which release happened */
    b3Vec3 release_velocity;
    float stone_age;
    float stone_mass;     /* kg, stone on the arm or in flight */
    float stone_radius;   /* m, matching stone_mass */
    float kill_y;         /* stones despawn below this; the chassis is sunk below kill_y + TREB_SUNK_MARGIN */
} Trebuchet;

TrebuchetSpec trebuchet_default_spec(void);

void trebuchet_build(Trebuchet *t, Physics *p, const TrebuchetSpec *spec, b3Vec3 pos, float yaw,
                     float kill_y);

/* Rescue: puts the whole rig back at (pos, yaw) as built, at rest, arm cocked, legs stowed.
 * The caller unloads any loaded stone first. */
void trebuchet_reset_pose(Trebuchet *t, b3Vec3 pos, float yaw);

/* Call before each physics step. */
void trebuchet_apply_input(Trebuchet *t, const TrebuchetInput *in, float dt);
/* Call after each physics step. */
void trebuchet_update(Trebuchet *t, float dt);

float trebuchet_stone_radius(const TrebuchetSpec *spec, float mass);
/* Welds a stone of the given mass to the arm tip; false if loaded, in flight, uncocked or mass <= 0. */
bool trebuchet_load_stone(Trebuchet *t, float mass);
/* Removes a loaded stone while the arm is cocked. */
bool trebuchet_unload_stone(Trebuchet *t);
/* Removes a released stone early (range mode reloads once a shot has landed). */
void trebuchet_despawn_stone(Trebuchet *t);
/* False unless a stone is loaded, the arm is cocked and the legs are planted. */
bool trebuchet_fire(Trebuchet *t, float power);
bool trebuchet_legs_planted(const Trebuchet *t);

float trebuchet_arm_angle(const Trebuchet *t);
float trebuchet_yaw(const Trebuchet *t);
bool trebuchet_is_sunk(const Trebuchet *t);

b3Vec3 trebuchet_predict_release_point(const Trebuchet *t);
b3Vec3 trebuchet_predict_release_velocity(const Trebuchet *t, float power);

#endif
