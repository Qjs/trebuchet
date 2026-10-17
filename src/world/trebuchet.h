#ifndef TREB_WORLD_TREBUCHET_H
#define TREB_WORLD_TREBUCHET_H

#include "physics/physics.h"

#include <stdbool.h>

#define TREB_MAX_PARTS 16
#define TREB_DEG(d) ((d) * (B3_PI / 180.0f))
#define TREB_ARM_REST TREB_DEG(-30.0f)
#define TREB_RELEASE_MIN TREB_DEG(15.0f)
#define TREB_RELEASE_MAX TREB_DEG(75.0f)
#define TREB_WHEEL_MOUNT_Y (-0.3f)        /* chassis-local y of each wheel joint anchor, m */
#define TREB_SUNK_MARGIN 0.5f             /* chassis is sunk this far above kill_y: a rig on the seabed rests ~1 m above it */
#define TREB_SUSPENSION_TRAVEL 0.25f      /* suspension limits are +/- this about the mount, m */

/* Tunables. Milestone 2 upgrades modify this struct. */
typedef struct TrebuchetSpec {
    float arm_length;    /* m; the throwing side is 0.75 * arm_length */
    float motor_torque;  /* N*m, arm motor */
    float max_arm_speed; /* rad/s at power 1.0 */
    float stone_radius;  /* m */
    float stone_density; /* kg/m^3 */
    int ammo;
} TrebuchetSpec;

typedef struct TrebuchetInput {
    float throttle;      /* -1..1, ignored while braced */
    float steer;         /* -1..1, >0 turns left (+X when facing +Z) */
    bool brace;          /* lock wheels for aiming/firing */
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
    ArmState arm_state;
    float release_angle; /* arm joint angle at which the stone lets go */
    bool braced;
    bool stone_loaded;    /* stone welded to the arm */
    bool stone_in_flight; /* stone released and still alive */
    bool just_released;   /* true only for the update in which release happened */
    b3Vec3 release_velocity;
    float stone_age;
    int ammo;             /* stones not yet loaded */
    float kill_y;         /* stones despawn below this; the chassis is sunk below kill_y + TREB_SUNK_MARGIN */
} Trebuchet;

TrebuchetSpec trebuchet_default_spec(void);

void trebuchet_build(Trebuchet *t, Physics *p, const TrebuchetSpec *spec, b3Vec3 pos, float yaw,
                     float kill_y);

/* Call before each physics step. */
void trebuchet_apply_input(Trebuchet *t, const TrebuchetInput *in, float dt);
/* Call after each physics step. */
void trebuchet_update(Trebuchet *t, float dt);

bool trebuchet_load_stone(Trebuchet *t);
bool trebuchet_fire(Trebuchet *t, float power);

float trebuchet_arm_angle(const Trebuchet *t);
float trebuchet_yaw(const Trebuchet *t);
bool trebuchet_is_sunk(const Trebuchet *t);

b3Vec3 trebuchet_predict_release_point(const Trebuchet *t);
b3Vec3 trebuchet_predict_release_velocity(const Trebuchet *t, float power);

#endif
