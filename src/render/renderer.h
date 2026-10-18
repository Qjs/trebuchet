#ifndef TREB_RENDER_RENDERER_H
#define TREB_RENDER_RENDERER_H

#include <stdbool.h>

typedef struct Vertex {
    float pos[3];
    float normal[3];
    float color[3];
} Vertex;

typedef struct Mesh {
    unsigned int vao;
    unsigned int vbo;
    int count;
} Mesh;

typedef struct Renderer {
    unsigned int lit_prog;
    int lit_mvp;
    int lit_model;
    int lit_sun;
    int lit_tint;
    unsigned int line_prog;
    int line_mvp;
    int line_color;
    unsigned int line_vao;
    unsigned int line_vbo;
    float view_proj[16];
} Renderer;

bool renderer_init(Renderer *r);
void renderer_shutdown(Renderer *r);
Mesh renderer_upload(const Vertex *v, int count);
void renderer_free_mesh(Mesh *m);
void renderer_begin(Renderer *r, int width, int height, const float view_proj[16]);
/* tint multiplies vertex color; tint[3] < 1 draws blended without depth writes. */
void renderer_draw(Renderer *r, const Mesh *m, const float model[16], const float tint[4]);
/* color[3] < 1 blends. */
void renderer_draw_line_strip(Renderer *r, const float *xyz, int count, const float color[4]);
/* Separate segments: count vertices, two per segment. */
void renderer_draw_lines(Renderer *r, const float *xyz, int count, const float color[4]);

#endif
