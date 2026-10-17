#include "app.h"

#include <stdlib.h>
#include <time.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>

static void web_frame(void *arg) {
    app_frame((App *)arg);
}
#endif

int main(int argc, char **argv) {
    uint32_t seed = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 10) : (uint32_t)time(NULL);
    App *app = app_create(seed);
    if (!app) {
        return 1;
    }
#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop_arg(web_frame, app, 0, false);
    return 0;
#else
    while (app_frame(app)) {
    }
    app_destroy(app);
    return 0;
#endif
}
