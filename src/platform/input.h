#ifndef TREB_PLATFORM_INPUT_H
#define TREB_PLATFORM_INPUT_H

#include <SDL3/SDL.h>
#include <stdbool.h>

typedef struct InputState {
    bool key_w, key_a, key_s, key_d; /* held */
    bool space_down;                 /* held: charge / fire */
    bool x_pressed;                  /* edges, cleared each frame */
    bool enter_pressed;
    bool escape_pressed; /* pause menu; only closing the window quits */
    bool r_pressed;
    bool q_pressed; /* cycle cargo */
    bool g_pressed; /* toggle the shot graph */
    bool e_pressed;
    bool f1_pressed;
    bool lmb_down; /* held */
    bool rmb_down;
    float mouse_dx, mouse_dy; /* per frame */
    float wheel;              /* per frame */
    bool quit;
} InputState;

void input_begin_frame(InputState *in);
/* ui_mouse / ui_keyboard: ImGui wants that device; presses are ignored, releases still apply. */
void input_handle_event(InputState *in, const SDL_Event *e, bool ui_mouse, bool ui_keyboard);

#endif
