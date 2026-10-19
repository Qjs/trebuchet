#include "platform/audio.h"

#include <SDL3/SDL.h>
#include <stdio.h>

#define AUDIO_RATE 48000
#define AUDIO_CHUNK 512

static SDL_AudioStream *stream;
static Synth synth; /* rendered on SDL's audio thread, under the stream lock */

/* SDL calls this with the stream locked whenever the device needs more samples. */
static void SDLCALL feed(void *userdata, SDL_AudioStream *s, int additional_amount, int total_amount) {
    (void)userdata;
    (void)total_amount;
    float buf[AUDIO_CHUNK];
    int frames = additional_amount / (int)sizeof(float);
    while (frames > 0) {
        int n = frames < AUDIO_CHUNK ? frames : AUDIO_CHUNK;
        synth_render(&synth, buf, n);
        SDL_PutAudioStreamData(s, buf, n * (int)sizeof(float));
        frames -= n;
    }
}

bool audio_init(void) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        fprintf(stderr, "no audio: %s\n", SDL_GetError());
        return false;
    }
    synth_init(&synth, (float)AUDIO_RATE, SDL_GetTicksNS());
    SDL_AudioSpec spec = {.format = SDL_AUDIO_F32, .channels = 1, .freq = AUDIO_RATE};
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, NULL);
    if (!stream) {
        fprintf(stderr, "no audio device: %s\n", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    SDL_ResumeAudioStreamDevice(stream); /* device streams open paused */
    return true;
}

void audio_shutdown(void) {
    if (stream) {
        SDL_DestroyAudioStream(stream);
        stream = NULL;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
}

void audio_update(const SynthParams *p, float bump, float groan) {
    if (!stream || !SDL_LockAudioStream(stream)) {
        return;
    }
    synth_set(&synth, p);
    if (bump > 0.0f) {
        synth_bump(&synth, bump);
    }
    if (groan > 0.0f) {
        synth_groan(&synth, groan);
    }
    SDL_UnlockAudioStream(stream);
}
