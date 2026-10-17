#ifndef TREB_RENDER_CAPTURE_H
#define TREB_RENDER_CAPTURE_H

#include <stdbool.h>

/* Dev aid: write the current framebuffer as an upright binary PPM (P6). */
bool capture_write_ppm(const char *path, int width, int height);

#endif
