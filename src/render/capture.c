#include "render/capture.h"

#include "render/gl.h"

#include <stdio.h>
#include <stdlib.h>

bool capture_write_ppm(const char *path, int width, int height) {
    if (width < 1 || height < 1) {
        return false;
    }
    size_t row = (size_t)width * 3u;
    unsigned char *buf = malloc(row * (size_t)height);
    if (!buf) {
        return false;
    }
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, buf);
    FILE *f = fopen(path, "wb");
    bool ok = f != NULL;
    if (ok) {
        ok = fprintf(f, "P6\n%d %d\n255\n", width, height) > 0;
        for (int y = height - 1; ok && y >= 0; --y) {
            ok = fwrite(buf + (size_t)y * row, 1, row, f) == row;
        }
        if (fclose(f) != 0) {
            ok = false;
        }
    }
    free(buf);
    return ok;
}
