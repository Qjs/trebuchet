#ifndef TREB_AUDIO_SFX_TUNING_H
#define TREB_AUDIO_SFX_TUNING_H

/* Every number of the procedural sound effects. Edit here and rebuild; nothing else hard-codes these.
 * Gains are linear amplitudes before the master/effects volume and the soft clip. */

/* X(name, type, value) */
#define TREB_SFX_TUNING(X)                                                                          \
    /* Synth */                                                                                     \
    X(SFX_SMOOTH_SECONDS, float, 0.05f)      /* parameter glide, so changes never click */          \
    /* Wheels rolling: low-passed noise, a once-per-turn thump, a rumble and gravel ticks */        \
    X(SFX_ROLL_FULL_SPEED, float, 10.0f)     /* m/s ground speed at full rolling loudness */        \
    X(SFX_ROLL_GAIN, float, 0.35f)                                                                  \
    X(SFX_ROLL_CUTOFF_MIN, float, 120.0f)    /* Hz, noise brightness at a crawl */                   \
    X(SFX_ROLL_CUTOFF_MAX, float, 900.0f)    /* Hz, at full speed */                                 \
    X(SFX_ROLL_RUMBLE_GAIN, float, 0.9f)                                                            \
    X(SFX_ROLL_RUMBLE_CUTOFF, float, 55.0f)  /* Hz */                                               \
    X(SFX_ROLL_THUMP_METERS, float, 5.0f)    /* m rolled per thump (one wheel turn) */               \
    X(SFX_ROLL_THUMP_DEPTH, float, 0.6f)     /* 0..1 loudness swing over a turn */                   \
    X(SFX_ROLL_CRUNCH_RATE, float, 40.0f)    /* gravel ticks per second at full speed */             \
    X(SFX_ROLL_CRUNCH_GAIN, float, 0.25f)                                                           \
    X(SFX_ROLL_CRUNCH_DECAY, float, 0.004f)  /* s */                                                \
    /* Bumps: a falling-pitch thud when the chassis jolts upward */                                 \
    X(SFX_BUMP_FREQ, float, 70.0f)           /* Hz */                                               \
    X(SFX_BUMP_DECAY, float, 0.09f)          /* s */                                                \
    X(SFX_BUMP_GAIN, float, 0.8f)                                                                   \
    X(SFX_BUMP_MIN_DV, float, 0.6f)          /* m/s upward velocity jump in one frame that thuds */  \
    X(SFX_BUMP_FULL_DV, float, 4.0f)         /* m/s jump at full thud */                             \
    /* Arm creak: stick-slip clicks rung through three timber resonances */                         \
    X(SFX_CREAK_FREQ, float, 380.0f)         /* Hz, lowest resonance at no load */                   \
    X(SFX_CREAK_PITCH_LOAD, float, 0.35f)    /* resonances rise by this fraction at full load */     \
    X(SFX_CREAK_RING, float, 0.018f)         /* s, resonance ring time */                            \
    X(SFX_CREAK_PULSE_MIN, float, 6.0f)      /* slips per second at rate 0 */                        \
    X(SFX_CREAK_PULSE_MAX, float, 70.0f)     /* at rate 1 */                                         \
    X(SFX_CREAK_JITTER, float, 0.35f)        /* 0..1 randomness of the slip spacing */              \
    X(SFX_CREAK_EPISODE, float, 0.18f)       /* s between changes of the creak's swell */            \
    X(SFX_CREAK_GAIN, float, 0.5f)                                                                  \
    X(SFX_CREAK_RESET_LOAD, float, 0.7f)     /* winching the arm back */                             \
    X(SFX_CREAK_FULL_SPEED, float, 1.5f)     /* rad/s arm speed at full creak rate */                \
    X(SFX_CREAK_HOLD_LOAD, float, 0.35f)     /* holding a stone of SFX_CREAK_HOLD_MASS cocked */     \
    X(SFX_CREAK_HOLD_MASS, float, 230.0f)    /* kg, a typical stone */                               \
    X(SFX_CREAK_HOLD_RATE, float, 0.05f)                                                            \
    X(SFX_CREAK_SWING_LOAD, float, 0.5f)     /* during the throw, under the groan */                 \
    /* Throw groan: a rising buzz of slips through lower resonances, decaying */                    \
    X(SFX_GROAN_FREQ, float, 210.0f)         /* Hz, lowest resonance */                              \
    X(SFX_GROAN_PULSE_START, float, 45.0f)   /* slips per second at the start of the throw */        \
    X(SFX_GROAN_PULSE_END, float, 110.0f)    /* after SFX_GROAN_SWEEP */                             \
    X(SFX_GROAN_SWEEP, float, 0.35f)         /* s */                                                \
    X(SFX_GROAN_DECAY, float, 0.22f)         /* s, envelope time constant */                         \
    X(SFX_GROAN_RING, float, 0.03f)          /* s */                                                \
    X(SFX_GROAN_GAIN, float, 0.9f)

#define TREB_SFX_CONST(name, type, value) static const type name = value;
TREB_SFX_TUNING(TREB_SFX_CONST)
#undef TREB_SFX_CONST

#endif
