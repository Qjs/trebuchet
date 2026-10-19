#ifndef TREB_PLATFORM_AUDIO_H
#define TREB_PLATFORM_AUDIO_H

#include "audio/synth.h"

#include <stdbool.h>

/* Plays the procedural synth on the default output device (SDL audio stream; works on the web once the
 * page has had a click or key press). Without a device the game runs silent and these calls do nothing. */

bool audio_init(void);
void audio_shutdown(void);
/* This frame's parameters plus any one-shot thud (bump) or throw groan (0 = none). */
void audio_update(const SynthParams *p, float bump, float groan);

#endif
