#ifndef TREB_APP_H
#define TREB_APP_H

#include <stdbool.h>
#include <stdint.h>

typedef struct App App;

App *app_create(uint32_t seed); /* NULL on failure (reason printed to stderr) */
bool app_frame(App *app);       /* false when the user quits */
void app_destroy(App *app);

#endif
