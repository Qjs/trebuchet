#include "platform/storage.h"

#include <SDL3/SDL.h>
#include <string.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>

EM_JS_DEPS(treb_storage, "$UTF8ToString,$stringToUTF8");

EM_JS(int, web_storage_load, (char *buf, int cap), {
    var v = null;
    try {
        v = window.localStorage.getItem("trebuchet.cfg");
    } catch (e) {
    }
    if (v === null) {
        return 0;
    }
    stringToUTF8(v, buf, cap);
    return 1;
});

EM_JS(void, web_storage_save, (const char *text), {
    try {
        window.localStorage.setItem("trebuchet.cfg", UTF8ToString(text));
    } catch (e) {
    }
});

bool storage_load(char *buf, size_t cap) {
    return cap > 0 && web_storage_load(buf, (int)cap) != 0;
}

bool storage_save(const char *text) {
    web_storage_save(text);
    return true;
}

#else

/* <pref dir>/trebuchet.cfg; caller SDL_free()s. NULL when SDL has no pref dir. */
static char *config_path(void) {
    char *dir = SDL_GetPrefPath("QED Laboratory", "Trebuchet");
    if (!dir) {
        return NULL;
    }
    size_t n = strlen(dir) + sizeof "trebuchet.cfg";
    char *path = SDL_malloc(n);
    if (path) {
        SDL_snprintf(path, n, "%strebuchet.cfg", dir);
    }
    SDL_free(dir);
    return path;
}

bool storage_load(char *buf, size_t cap) {
    char *path = config_path();
    if (!path || cap == 0) {
        SDL_free(path);
        return false;
    }
    size_t size = 0;
    void *data = SDL_LoadFile(path, &size);
    SDL_free(path);
    if (!data) {
        return false;
    }
    size_t n = size < cap - 1 ? size : cap - 1;
    memcpy(buf, data, n);
    buf[n] = '\0';
    SDL_free(data);
    return true;
}

bool storage_save(const char *text) {
    char *path = config_path();
    if (!path) {
        return false;
    }
    bool ok = SDL_SaveFile(path, text, strlen(text));
    SDL_free(path);
    return ok;
}

#endif
