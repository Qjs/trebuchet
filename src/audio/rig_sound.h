#ifndef TREB_AUDIO_RIG_SOUND_H
#define TREB_AUDIO_RIG_SOUND_H

#include "audio/synth.h"
#include "world/trebuchet.h"

#include <stdbool.h>

/* Reads the trebuchet's state once a frame and turns it into synth parameters and one-shot events. */
typedef struct RigSound {
    bool primed;      /* the previous frame's readings are valid */
    float prev_vy;    /* chassis vertical velocity, m/s */
    float prev_angle; /* arm joint angle, rad */
    ArmState prev_arm;
} RigSound;

typedef struct RigSoundFrame {
    SynthParams params; /* volume left at 0: the caller applies the settings */
    float bump;         /* 0..1 thud this frame, 0 = none */
    float groan;        /* 0..1 throw groan starting this frame, 0 = none */
} RigSoundFrame;

/* Forget the previous frame (new rig, teleport, or coming back from a pause). */
void rig_sound_reset(RigSound *rs);
/* Average horizontal speed of the wheels touching the ground, m/s; 0 when none touch or the wheels are locked. */
float rig_sound_rolling_speed(const Trebuchet *t);
void rig_sound_update(RigSound *rs, const Trebuchet *t, float dt, RigSoundFrame *out);

#endif
