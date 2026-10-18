#include "world/trebuchet.h"

#include <math.h>
#include <stddef.h>

/* ---- Geometry (chassis-local, meters). Forward is +Z, up is +Y. ---- */
static const b3Vec3 CHASSIS_HALF = {1.5f, 0.3f, 2.5f};
static const float CHASSIS_DENSITY = 1500.0f;
static const b3Vec3 UPRIGHT_HALF = {0.15f, 2.0f, 0.15f};
static const float UPRIGHT_X = 1.2f;
static const float UPRIGHT_Y = 2.3f;
static const float FRAME_DENSITY = 300.0f;
static const b3Vec3 PIVOT = {0.0f, 4.2f, 0.0f};

static const float WHEEL_RADIUS = 0.8f;
static const float WHEEL_WIDTH = 0.4f;
static const float WHEEL_Y = TREB_WHEEL_MOUNT_Y;
static const float WHEEL_Z = 1.8f;
static const float WHEEL_DENSITY = 500.0f;
/* Box3D scales suspension stiffness by the joint's axial effective mass, which for this heavy
 * chassis is ~the wheel mass (k = m_wheel * (2 pi Hz)^2). Changing WHEEL_DENSITY/size or the
 * chassis load therefore changes static sag: at 3 Hz the ~392 kg wheels gave k ~139 kN/m and
 * ~0.256 m sag (bottomed on the 0.25 m limit). 5 Hz gives roughly 0.09 m. */
static const float SUSPENSION_HZ = 5.0f;

/* ---- Drive ---- */
static const float BRAKE_TORQUE = 60000.0f;
static const float STEER_TORQUE = 20000.0f;
static const float YAW_NUDGE_RATE = 0.4f; /* rad/s */

/* ---- Arm ---- */
static const float ARM_HALF_WIDTH = 0.15f;
static const float ARM_DENSITY = 100.0f;
static const float ARM_UPPER = TREB_DEG(120.0f);
static const float ARM_RESET_SPEED = 1.5f;
static const float ARM_HOLD_GAIN = 4.0f;
static const float ARM_COCKED_TOLERANCE = 0.03f;
static const float THROW_FRACTION = 0.75f;
static const float ARM_EFFICIENCY = 0.85f; /* share of motor work reaching arm + stone; fitted (preview test) */

/* ---- Outrigger legs (visual only; the wheel brake holds the rig) ----
 * Each leg hinges about chassis x just off an end face and swings from pointing straight up
 * (stowed) out and down to LEG_PLANTED_ANGLE, where its foot pad sits at wheel-bottom height. */
static const float LEG_HINGE_X = 1.2f;
static const float LEG_HINGE_Z = 2.6f;
static const float LEG_LENGTH = 1.2f;
static const b3Vec3 LEG_HALF = {0.1f, 0.6f, 0.1f}; /* y half = LEG_LENGTH / 2 */
static const b3Vec3 FOOT_HALF = {0.3f, 0.06f, 0.3f};
static const float LEG_PLANTED_ANGLE = TREB_DEG(145.0f); /* from +y toward the outward end */

static const b3Vec3 RACK_HALF = {1.2f, 0.15f, 0.5f};
static const b3Vec3 RACK_OFFSET = {0.0f, 0.45f, -1.7f};

static const float STONE_LIFETIME = 8.0f;
static const int TREB_GROUP = -1; /* rig parts never collide with each other */

/* Wheel joint frame A: local x -> chassis up (suspension/steer), local z -> chassis +x (axle).
 * This is the 120 degree rotation about (1,1,1). */
static const b3Quat WHEEL_FRAME_Q = {{0.5f, 0.5f, 0.5f}, 0.5f};

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Revolute frame: local z -> chassis +x, so positive joint angle rotates the arm about +X. */
static b3Quat arm_axis_q(void) {
    return b3MakeQuatFromAxisAngle(b3Vec3_axisY, 0.5f * B3_PI);
}

static float throw_length(const Trebuchet *t) {
    return THROW_FRACTION * t->spec.arm_length;
}

static b3BodyId make_body(b3WorldId world, b3Vec3 pos, b3Quat rot) {
    b3BodyDef bd = b3DefaultBodyDef();
    bd.type = b3_dynamicBody;
    bd.position = pos;
    bd.rotation = rot;
    bd.enableSleep = false; /* player vehicle: motors must always respond */
    return b3CreateBody(world, &bd);
}

static b3ShapeDef part_shape_def(float density, float friction) {
    b3ShapeDef sd = b3DefaultShapeDef();
    sd.density = density;
    sd.baseMaterial.friction = friction;
    sd.filter.groupIndex = TREB_GROUP;
    return sd;
}

static void push_part(Trebuchet *t, b3BodyId body, TrebPartKind kind, b3Transform local, b3Vec3 half) {
    if (t->part_count < TREB_MAX_PARTS) {
        t->parts[t->part_count++] = (TrebPart){body, kind, local, half};
    }
}

static void add_box_part(Trebuchet *t, b3BodyId body, b3Vec3 half, b3Vec3 offset, float density) {
    b3ShapeDef sd = part_shape_def(density, 0.6f);
    b3BoxHull box = b3MakeBoxHull(half.x, half.y, half.z);
    b3Transform local = {offset, b3Quat_identity};
    b3CreateTransformedHullShape(body, &sd, &box.base, local, (b3Vec3){1.0f, 1.0f, 1.0f});
    push_part(t, body, TREB_PART_BOX, local, half);
}

/* Legs 0,1 front (+z), 2,3 rear; odd legs on -x. Smoothstep eases both deploy and stow. */
static void pose_legs(Trebuchet *t) {
    float u = t->leg_deploy;
    float phi = LEG_PLANTED_ANGLE * u * u * (3.0f - 2.0f * u);
    for (int i = 0; i < 4; ++i) {
        float sx = (i & 1) ? -1.0f : 1.0f;
        float sz = i < 2 ? 1.0f : -1.0f;
        b3Vec3 hinge = {sx * LEG_HINGE_X, 0.0f, sz * LEG_HINGE_Z};
        b3Vec3 dir = {0.0f, cosf(phi), sz * sinf(phi)};
        b3Quat q = b3MakeQuatFromAxisAngle(b3Vec3_axisX, sz * phi); /* local +y -> dir */
        t->parts[t->leg_part + i].local = (b3Transform){b3MulAdd(hinge, 0.5f * LEG_LENGTH, dir), q};
        t->parts[t->leg_part + 4 + i].local =
            (b3Transform){b3MulAdd(hinge, LEG_LENGTH, dir), b3Quat_identity}; /* swivel foot stays level */
    }
}

TrebuchetSpec trebuchet_default_spec(void) {
    return (TrebuchetSpec){
        .arm_length = 8.0f,
        .motor_torque = 160000.0f,
        .max_arm_speed = 6.5f,
        .cargo_capacity = 3,
        .pickup_radius = 6.0f,
        .stone_density = 2400.0f,
        .counterweight_half = 0.5f,
        .drive_torque = 30000.0f,
        .max_wheel_speed = 8.0f,
        .wheel_x = 1.8f,
        .wheel_friction = 1.2f,
        .max_steer = TREB_DEG(30.0f),
        .extra_chassis_mass = 0.0f,
    };
}

void trebuchet_build(Trebuchet *t, Physics *p, const TrebuchetSpec *spec, b3Vec3 pos, float yaw,
                     float kill_y) {
    *t = (Trebuchet){0};
    t->spec = *spec;
    t->world = p->world;
    t->kill_y = kill_y;
    t->release_angle = TREB_DEG(45.0f);
    t->arm_state = ARM_COCKED;

    b3Quat cq = b3MakeQuatFromAxisAngle(b3Vec3_axisY, yaw);
    b3Transform cx = {pos, cq};

    /* Chassis: base + two uprights + crossbar at the pivot. */
    t->chassis = make_body(t->world, pos, cq);
    add_box_part(t, t->chassis, CHASSIS_HALF, (b3Vec3){0.0f, 0.0f, 0.0f}, CHASSIS_DENSITY);
    add_box_part(t, t->chassis, UPRIGHT_HALF, (b3Vec3){UPRIGHT_X, UPRIGHT_Y, 0.0f}, FRAME_DENSITY);
    add_box_part(t, t->chassis, UPRIGHT_HALF, (b3Vec3){-UPRIGHT_X, UPRIGHT_Y, 0.0f}, FRAME_DENSITY);
    add_box_part(t, t->chassis, (b3Vec3){UPRIGHT_X + 0.15f, 0.12f, 0.12f}, PIVOT, FRAME_DENSITY);
    if (spec->extra_chassis_mass > 0.0f) {
        float volume = 8.0f * RACK_HALF.x * RACK_HALF.y * RACK_HALF.z;
        add_box_part(t, t->chassis, RACK_HALF, RACK_OFFSET, spec->extra_chassis_mass / volume);
    }

    /* Wheels: cylinder hull built along y, rotated so its axis is the body's local z (axle). */
    b3HullData *cyl = b3CreateCylinder(WHEEL_WIDTH, WHEEL_RADIUS, -0.5f * WHEEL_WIDTH, 16);
    b3Transform cyl_local = {{0.0f, 0.0f, 0.0f}, b3MakeQuatFromAxisAngle(b3Vec3_axisX, 0.5f * B3_PI)};
    b3Vec3 wheel_half = {WHEEL_RADIUS, 0.5f * WHEEL_WIDTH, WHEEL_RADIUS};
    b3Quat wheel_q = b3MulQuat(cq, WHEEL_FRAME_Q);
    for (int i = 0; i < 4; ++i) {
        float sx = (i & 1) ? -1.0f : 1.0f;
        bool front = i < 2;
        float sz = front ? 1.0f : -1.0f;
        b3Vec3 mount = {sx * spec->wheel_x, WHEEL_Y, sz * WHEEL_Z};

        b3BodyId wheel = make_body(t->world, b3TransformPoint(cx, mount), wheel_q);
        b3ShapeDef sd = part_shape_def(WHEEL_DENSITY, spec->wheel_friction);
        b3CreateTransformedHullShape(wheel, &sd, cyl, cyl_local, (b3Vec3){1.0f, 1.0f, 1.0f});
        push_part(t, wheel, TREB_PART_WHEEL, cyl_local, wheel_half);

        b3WheelJointDef jd = b3DefaultWheelJointDef();
        jd.base.bodyIdA = t->chassis;
        jd.base.bodyIdB = wheel;
        jd.base.localFrameA = (b3Transform){mount, WHEEL_FRAME_Q};
        jd.base.localFrameB = b3Transform_identity;
        jd.enableSuspensionSpring = true;
        jd.suspensionHertz = SUSPENSION_HZ;
        jd.suspensionDampingRatio = 0.8f;
        jd.enableSuspensionLimit = true;
        jd.lowerSuspensionLimit = -TREB_SUSPENSION_TRAVEL;
        jd.upperSuspensionLimit = TREB_SUSPENSION_TRAVEL;
        jd.enableSpinMotor = true;
        jd.maxSpinTorque = front ? 0.0f : spec->drive_torque;
        jd.spinSpeed = 0.0f;
        jd.enableSteering = front;
        jd.steeringHertz = 5.0f;
        jd.steeringDampingRatio = 0.9f;
        jd.maxSteeringTorque = STEER_TORQUE;
        jd.targetSteeringAngle = 0.0f;
        jd.enableSteeringLimit = front;
        jd.lowerSteeringLimit = -spec->max_steer;
        jd.upperSteeringLimit = spec->max_steer;

        t->wheels[i] = wheel;
        t->wheel_joints[i] = b3CreateWheelJoint(t->world, &jd);
    }
    b3DestroyHull(cyl);

    /* Arm: pivot at the body origin, throwing tip at local (0,0,-0.75L), counterweight at +0.25L. */
    float L = spec->arm_length;
    b3Quat aq = b3MulQuat(cq, b3MakeQuatFromAxisAngle(b3Vec3_axisX, TREB_ARM_REST));
    t->arm = make_body(t->world, b3TransformPoint(cx, PIVOT), aq);
    add_box_part(t, t->arm, (b3Vec3){ARM_HALF_WIDTH, ARM_HALF_WIDTH, 0.5f * L},
                 (b3Vec3){0.0f, 0.0f, -0.25f * L}, ARM_DENSITY);
    float cw = spec->counterweight_half;
    add_box_part(t, t->arm, (b3Vec3){cw, cw, cw}, (b3Vec3){0.0f, 0.0f, 0.25f * L}, ARM_DENSITY);

    b3RevoluteJointDef rd = b3DefaultRevoluteJointDef();
    rd.base.bodyIdA = t->chassis;
    rd.base.bodyIdB = t->arm;
    rd.base.localFrameA = (b3Transform){PIVOT, arm_axis_q()};
    rd.base.localFrameB = (b3Transform){{0.0f, 0.0f, 0.0f}, arm_axis_q()};
    rd.enableLimit = true;
    rd.lowerAngle = TREB_ARM_REST - TREB_DEG(5.0f);
    rd.upperAngle = ARM_UPPER;
    rd.enableMotor = true;
    rd.maxMotorTorque = spec->motor_torque;
    rd.motorSpeed = 0.0f;
    t->arm_joint = b3CreateRevoluteJoint(t->world, &rd);

    for (int i = 0; i < 4; ++i) {
        t->rel_wheel[i] = b3InvMulTransforms(cx, b3Body_GetTransform(t->wheels[i]));
    }
    t->rel_arm = b3InvMulTransforms(cx, b3Body_GetTransform(t->arm));

    t->leg_part = t->part_count;
    for (int i = 0; i < 8; ++i) {
        push_part(t, t->chassis, TREB_PART_BOX, b3Transform_identity, i < 4 ? LEG_HALF : FOOT_HALF);
    }
    pose_legs(t);
}

static void place_body(b3BodyId body, b3Transform xf) {
    b3Body_SetTransform(body, xf.p, xf.q);
    b3Body_SetLinearVelocity(body, b3Vec3_zero);
    b3Body_SetAngularVelocity(body, b3Vec3_zero);
}

void trebuchet_reset_pose(Trebuchet *t, b3Vec3 pos, float yaw) {
    b3Transform cx = {pos, b3MakeQuatFromAxisAngle(b3Vec3_axisY, yaw)};
    place_body(t->chassis, cx);
    for (int i = 0; i < 4; ++i) {
        place_body(t->wheels[i], b3MulTransforms(cx, t->rel_wheel[i]));
    }
    place_body(t->arm, b3MulTransforms(cx, t->rel_arm));
    t->arm_state = ARM_COCKED;
    t->leg_deploy = 0.0f;
    pose_legs(t);
}

static void rotate_body_about(b3BodyId body, b3Vec3 pivot, b3Quat r) {
    b3Vec3 pos = b3Body_GetPosition(body);
    b3Quat rot = b3Body_GetRotation(body);
    b3Vec3 new_pos = b3Add(pivot, b3RotateVector(r, b3Sub(pos, pivot)));
    b3Body_SetTransform(body, new_pos, b3NormalizeQuat(b3MulQuat(r, rot)));
}

static void rotate_rig(Trebuchet *t, float dyaw) {
    b3Quat r = b3MakeQuatFromAxisAngle(b3Vec3_axisY, dyaw);
    b3Vec3 pivot = b3Body_GetPosition(t->chassis);
    rotate_body_about(t->chassis, pivot, r);
    for (int i = 0; i < 4; ++i) {
        rotate_body_about(t->wheels[i], pivot, r);
    }
    rotate_body_about(t->arm, pivot, r);
    if (t->stone_loaded) {
        rotate_body_about(t->stone, pivot, r);
    }
}

void trebuchet_apply_input(Trebuchet *t, const TrebuchetInput *in, float dt) {
    t->braced = in->brace;
    float step = dt / TREB_LEG_DEPLOY_SECONDS;
    t->leg_deploy = clampf(t->leg_deploy + (in->brace ? step : -step), 0.0f, 1.0f);
    pose_legs(t);
    bool locked = in->brace || t->leg_deploy > 0.0f; /* no driving until the legs are stowed */
    float throttle = clampf(in->throttle, -1.0f, 1.0f);
    float steer = clampf(in->steer, -1.0f, 1.0f);
    for (int i = 0; i < 4; ++i) {
        b3JointId j = t->wheel_joints[i];
        bool front = i < 2;
        if (locked) {
            b3WheelJoint_SetSpinMotorSpeed(j, 0.0f);
            b3WheelJoint_SetMaxSpinTorque(j, BRAKE_TORQUE);
        } else if (front) {
            b3WheelJoint_SetSpinMotorSpeed(j, 0.0f);
            b3WheelJoint_SetMaxSpinTorque(j, 0.0f);
        } else {
            /* Positive spin about the axle (+x) rolls the vehicle toward +z. */
            b3WheelJoint_SetSpinMotorSpeed(j, throttle * t->spec.max_wheel_speed);
            b3WheelJoint_SetMaxSpinTorque(j, t->spec.drive_torque);
        }
        if (front) {
            b3WheelJoint_SetTargetSteeringAngle(j, locked ? 0.0f : steer * t->spec.max_steer);
        }
    }
    if (in->brace && in->aim_yaw_nudge != 0.0f) {
        rotate_rig(t, clampf(in->aim_yaw_nudge, -1.0f, 1.0f) * YAW_NUDGE_RATE * dt);
    }
}

static void arm_drive_toward(Trebuchet *t, float target, float angle) {
    float speed = clampf(ARM_HOLD_GAIN * (target - angle), -ARM_RESET_SPEED, ARM_RESET_SPEED);
    b3RevoluteJoint_SetMaxMotorTorque(t->arm_joint, t->spec.motor_torque);
    b3RevoluteJoint_SetMotorSpeed(t->arm_joint, speed);
}

static void release_stone(Trebuchet *t) {
    if (b3Joint_IsValid(t->stone_weld)) {
        b3DestroyJoint(t->stone_weld, true);
    }
    t->stone_weld = b3_nullJointId;
    t->stone_loaded = false;
    t->stone_in_flight = true;
    t->stone_age = 0.0f;
    t->just_released = true;
    t->release_velocity = b3Body_GetLinearVelocity(t->stone);
}

static void despawn_stone(Trebuchet *t) {
    if (b3Body_IsValid(t->stone)) {
        b3DestroyBody(t->stone);
    }
    t->stone = b3_nullBodyId;
    t->stone_in_flight = false;
}

void trebuchet_despawn_stone(Trebuchet *t) {
    if (t->stone_in_flight) {
        despawn_stone(t);
    }
}

void trebuchet_update(Trebuchet *t, float dt) {
    t->just_released = false;
    float angle = trebuchet_arm_angle(t);
    switch (t->arm_state) {
    case ARM_SWINGING:
        if (angle >= t->release_angle) {
            if (t->stone_loaded) {
                release_stone(t);
            }
            t->arm_state = ARM_RESETTING;
            arm_drive_toward(t, TREB_ARM_REST, angle);
        }
        break;
    case ARM_RESETTING:
        arm_drive_toward(t, TREB_ARM_REST, angle);
        if (fabsf(angle - TREB_ARM_REST) < ARM_COCKED_TOLERANCE) {
            t->arm_state = ARM_COCKED;
        }
        break;
    case ARM_COCKED:
        arm_drive_toward(t, TREB_ARM_REST, angle);
        break;
    }

    if (t->stone_in_flight) {
        t->stone_age += dt;
        b3Vec3 sp = b3Body_GetPosition(t->stone);
        if (!b3Body_IsAwake(t->stone) || sp.y < t->kill_y || t->stone_age > STONE_LIFETIME) {
            despawn_stone(t);
        }
    }
}

float trebuchet_stone_radius(const TrebuchetSpec *spec, float mass) {
    return cbrtf(3.0f * mass / (4.0f * B3_PI * spec->stone_density));
}

bool trebuchet_load_stone(Trebuchet *t, float mass) {
    if (mass <= 0.0f || t->stone_loaded || t->stone_in_flight || t->arm_state != ARM_COCKED) {
        return false;
    }
    b3Vec3 tip_local = {0.0f, 0.0f, -throw_length(t)};
    b3BodyDef bd = b3DefaultBodyDef();
    bd.type = b3_dynamicBody;
    bd.position = b3Body_GetWorldPoint(t->arm, tip_local);
    bd.rotation = b3Body_GetRotation(t->arm);
    bd.isBullet = true;
    t->stone = b3CreateBody(t->world, &bd);
    b3ShapeDef sd = part_shape_def(t->spec.stone_density, 0.6f);
    float radius = trebuchet_stone_radius(&t->spec, mass);
    b3Sphere sphere = {{0.0f, 0.0f, 0.0f}, radius};
    b3CreateSphereShape(t->stone, &sd, &sphere);

    b3WeldJointDef wd = b3DefaultWeldJointDef();
    wd.base.bodyIdA = t->arm;
    wd.base.bodyIdB = t->stone;
    wd.base.localFrameA = (b3Transform){tip_local, b3Quat_identity};
    wd.base.localFrameB = b3Transform_identity;
    t->stone_weld = b3CreateWeldJoint(t->world, &wd);

    t->stone_loaded = true;
    t->stone_mass = mass;
    t->stone_radius = radius;
    return true;
}

bool trebuchet_unload_stone(Trebuchet *t) {
    if (!t->stone_loaded || t->arm_state != ARM_COCKED) {
        return false;
    }
    if (b3Joint_IsValid(t->stone_weld)) {
        b3DestroyJoint(t->stone_weld, true);
    }
    t->stone_weld = b3_nullJointId;
    if (b3Body_IsValid(t->stone)) {
        b3DestroyBody(t->stone);
    }
    t->stone = b3_nullBodyId;
    t->stone_loaded = false;
    return true;
}

bool trebuchet_fire(Trebuchet *t, float power) {
    if (!t->stone_loaded || t->arm_state != ARM_COCKED || !trebuchet_legs_planted(t)) {
        return false;
    }
    float pw = clampf(power, 0.2f, 1.0f);
    t->arm_state = ARM_SWINGING;
    b3RevoluteJoint_SetMaxMotorTorque(t->arm_joint, t->spec.motor_torque);
    b3RevoluteJoint_SetMotorSpeed(t->arm_joint, pw * t->spec.max_arm_speed);
    return true;
}

bool trebuchet_legs_planted(const Trebuchet *t) {
    return t->leg_deploy >= 1.0f;
}

float trebuchet_arm_angle(const Trebuchet *t) {
    return b3RevoluteJoint_GetAngle(t->arm_joint);
}

float trebuchet_yaw(const Trebuchet *t) {
    b3Vec3 f = b3RotateVector(b3Body_GetRotation(t->chassis), b3Vec3_axisZ);
    return atan2f(f.x, f.z);
}

bool trebuchet_is_sunk(const Trebuchet *t) {
    return b3Body_GetPosition(t->chassis).y < t->kill_y + TREB_SUNK_MARGIN;
}

/* Tip at joint angle a (chassis-local): pivot + (0, r sin a, -r cos a). */
b3Vec3 trebuchet_predict_release_point(const Trebuchet *t) {
    float r = throw_length(t);
    float a = t->release_angle;
    b3Vec3 local = {PIVOT.x, PIVOT.y + r * sinf(a), PIVOT.z - r * cosf(a)};
    return b3Body_GetWorldPoint(t->chassis, local);
}

/* Arm mass properties from the two box parts built in trebuchet_build: beam centered at -0.25L,
 * counterweight cube at +0.25L. com_z is the center-of-mass offset toward the counterweight. */
static void arm_mass_props(float L, float cw_half, float *mass, float *com_z, float *pivot_inertia) {
    float w = 2.0f * ARM_HALF_WIDTH;
    float s = 2.0f * cw_half;
    float m_beam = ARM_DENSITY * w * w * L;
    float m_cw = ARM_DENSITY * s * s * s;
    float z_beam = -0.25f * L;
    float z_cw = 0.25f * L;
    *mass = m_beam + m_cw;
    *com_z = (m_beam * z_beam + m_cw * z_cw) / *mass;
    *pivot_inertia = m_beam * (L * L + w * w) / 12.0f + m_beam * z_beam * z_beam +
                     m_cw * (s * s + s * s) / 12.0f + m_cw * z_cw * z_cw;
}

/* Energy model: motor work (eta * T * dtheta) plus counterweight drop, minus lifting the stone,
 * becomes arm + stone kinetic energy; capped by the commanded arm speed. */
static float predict_release_speed(const Trebuchet *t, float mass, float power) {
    float r = throw_length(t);
    float cap = clampf(power, 0.2f, 1.0f) * t->spec.max_arm_speed;
    float arm_mass = 0.0f;
    float com = 0.0f;
    float inertia = 0.0f;
    arm_mass_props(t->spec.arm_length, t->spec.counterweight_half, &arm_mass, &com, &inertia);
    float g = -b3World_GetGravity(t->world).y;
    float lift = sinf(t->release_angle) - sinf(TREB_ARM_REST);
    float e = ARM_EFFICIENCY * t->spec.motor_torque * (t->release_angle - TREB_ARM_REST) +
              (arm_mass * com - mass * r) * g * lift;
    float w = e > 0.0f ? sqrtf(2.0f * e / (inertia + mass * r * r)) : 0.0f;
    return fminf(w, cap) * r;
}

/* Direction: tip velocity of the arm at the release angle; magnitude from the energy model. */
b3Vec3 trebuchet_predict_release_velocity(const Trebuchet *t, float power) {
    float speed = predict_release_speed(t, t->stone_mass, power);
    float a = t->release_angle;
    b3Vec3 local = {0.0f, speed * cosf(a), speed * sinf(a)};
    return b3RotateVector(b3Body_GetRotation(t->chassis), local);
}
