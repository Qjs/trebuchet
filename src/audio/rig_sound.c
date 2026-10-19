#include "audio/rig_sound.h"

#include "audio/sfx_tuning.h"

#include <math.h>

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

void rig_sound_reset(RigSound *rs) {
    *rs = (RigSound){0};
}

static bool wheel_touching(b3BodyId wheel) {
    b3ContactData contacts[4];
    return b3Body_GetContactData(wheel, contacts, 4) > 0;
}

float rig_sound_rolling_speed(const Trebuchet *t) {
    if (t->leg_deploy > 0.0f) {
        return 0.0f; /* wheels locked: anything moving is sliding or being nudged round, not rolling */
    }
    float sum = 0.0f;
    int touching = 0;
    for (int i = 0; i < 4; ++i) {
        if (wheel_touching(t->wheels[i])) {
            b3Vec3 v = b3Body_GetLinearVelocity(t->wheels[i]);
            sum += hypotf(v.x, v.z);
            ++touching;
        }
    }
    return touching > 0 ? sum / (float)touching : 0.0f;
}

void rig_sound_update(RigSound *rs, const Trebuchet *t, float dt, RigSoundFrame *out) {
    *out = (RigSoundFrame){0};
    float vy = b3Body_GetLinearVelocity(t->chassis).y;
    float angle = trebuchet_arm_angle(t);
    float arm_speed = rs->primed && dt > 0.0f ? fabsf(angle - rs->prev_angle) / dt : 0.0f;

    out->params.roll_speed = rig_sound_rolling_speed(t);
    if (rs->primed) {
        float jolt = vy - rs->prev_vy; /* upward velocity gained this frame: the ground pushing back */
        if (jolt > SFX_BUMP_MIN_DV) {
            out->bump = clampf((jolt - SFX_BUMP_MIN_DV) / (SFX_BUMP_FULL_DV - SFX_BUMP_MIN_DV), 0.05f, 1.0f);
        }
        if (t->arm_state == ARM_SWINGING && rs->prev_arm == ARM_COCKED) {
            out->groan = clampf(b3RevoluteJoint_GetMotorSpeed(t->arm_joint) / t->spec.max_arm_speed, 0.2f, 1.0f);
        }
    }

    switch (t->arm_state) {
    case ARM_RESETTING:
        out->params.creak_load = SFX_CREAK_RESET_LOAD;
        out->params.creak_rate = clampf(arm_speed / SFX_CREAK_FULL_SPEED, 0.0f, 1.0f);
        break;
    case ARM_SWINGING:
        out->params.creak_load = SFX_CREAK_SWING_LOAD;
        out->params.creak_rate = 1.0f;
        break;
    case ARM_COCKED:
        if (t->stone_loaded) {
            out->params.creak_load = clampf(SFX_CREAK_HOLD_LOAD * t->stone_mass / SFX_CREAK_HOLD_MASS, 0.0f, 1.0f);
            out->params.creak_rate = SFX_CREAK_HOLD_RATE;
        }
        break;
    }

    rs->primed = true;
    rs->prev_vy = vy;
    rs->prev_angle = angle;
    rs->prev_arm = t->arm_state;
}
