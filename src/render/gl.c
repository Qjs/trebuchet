#include "render/gl.h"

#ifdef __EMSCRIPTEN__
bool gl_load(void) {
    return true;
}
#else
#include <SDL3/SDL.h>
#include <stdio.h>

#define TREB_GL_DEFINE(type, name) type treb_##name;
TREB_GL_FUNCS(TREB_GL_DEFINE)
#undef TREB_GL_DEFINE

bool gl_load(void) {
#define TREB_GL_LOAD(type, name)                                    \
    treb_##name = (type)SDL_GL_GetProcAddress(#name);               \
    if (!treb_##name) {                                             \
        fprintf(stderr, "GL: missing entry point %s\n", #name);     \
        return false;                                               \
    }
    TREB_GL_FUNCS(TREB_GL_LOAD)
#undef TREB_GL_LOAD
    return true;
}
#endif
