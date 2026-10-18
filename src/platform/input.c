#include "platform/input.h"

void input_begin_frame(InputState *in) {
    in->x_pressed = false;
    in->enter_pressed = false;
    in->escape_pressed = false;
    in->r_pressed = false;
    in->q_pressed = false;
    in->g_pressed = false;
    in->e_pressed = false;
    in->f1_pressed = false;
    in->mouse_dx = 0.0f;
    in->mouse_dy = 0.0f;
    in->wheel = 0.0f;
}

static void handle_key(InputState *in, SDL_Scancode sc, bool down, bool repeat) {
    switch (sc) {
    case SDL_SCANCODE_W:
        in->key_w = down;
        break;
    case SDL_SCANCODE_A:
        in->key_a = down;
        break;
    case SDL_SCANCODE_S:
        in->key_s = down;
        break;
    case SDL_SCANCODE_D:
        in->key_d = down;
        break;
    case SDL_SCANCODE_SPACE:
        in->space_down = down;
        break;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
        in->enter_pressed |= down && !repeat;
        break;
    case SDL_SCANCODE_X:
        in->x_pressed |= down && !repeat;
        break;
    case SDL_SCANCODE_R:
        in->r_pressed |= down && !repeat;
        break;
    case SDL_SCANCODE_G:
        in->g_pressed |= down && !repeat;
        break;
    case SDL_SCANCODE_Q:
        in->q_pressed |= down && !repeat;
        break;
    case SDL_SCANCODE_E:
        in->e_pressed |= down && !repeat;
        break;
    case SDL_SCANCODE_F1:
        in->f1_pressed |= down && !repeat;
        break;
    case SDL_SCANCODE_ESCAPE:
        in->escape_pressed |= down && !repeat;
        break;
    default:
        break;
    }
}

void input_handle_event(InputState *in, const SDL_Event *e, bool ui_mouse, bool ui_keyboard) {
    switch (e->type) {
    case SDL_EVENT_QUIT:
        in->quit = true;
        break;
    case SDL_EVENT_KEY_DOWN:
        if (!ui_keyboard) {
            handle_key(in, e->key.scancode, true, e->key.repeat);
        }
        break;
    case SDL_EVENT_KEY_UP:
        handle_key(in, e->key.scancode, false, false);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (!ui_mouse) {
            in->lmb_down |= e->button.button == SDL_BUTTON_LEFT;
            in->rmb_down |= e->button.button == SDL_BUTTON_RIGHT;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (e->button.button == SDL_BUTTON_LEFT) {
            in->lmb_down = false;
        }
        if (e->button.button == SDL_BUTTON_RIGHT) {
            in->rmb_down = false;
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        in->mouse_dx += e->motion.xrel;
        in->mouse_dy += e->motion.yrel;
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        if (!ui_mouse) {
            in->wheel += e->wheel.y;
        }
        break;
    default:
        break;
    }
}
