#include "render/renderer.h"

#include "render/gl.h"
#include "render/mat4.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef __EMSCRIPTEN__
static const char *SHADER_HEADER = "#version 300 es\nprecision highp float;\n";
#else
static const char *SHADER_HEADER = "#version 330 core\n";
#endif

static const char *LIT_VS =
    "layout(location = 0) in vec3 a_pos;\n"
    "layout(location = 1) in vec3 a_normal;\n"
    "layout(location = 2) in vec3 a_color;\n"
    "uniform mat4 u_mvp;\n"
    "uniform mat4 u_model;\n"
    "out vec3 v_normal;\n"
    "out vec3 v_color;\n"
    "void main() {\n"
    "    v_normal = mat3(u_model) * a_normal;\n"
    "    v_color = a_color;\n"
    "    gl_Position = u_mvp * vec4(a_pos, 1.0);\n"
    "}\n";

static const char *LIT_FS =
    "in vec3 v_normal;\n"
    "in vec3 v_color;\n"
    "uniform vec3 u_sun_dir;\n"
    "uniform vec4 u_tint;\n"
    "out vec4 o_color;\n"
    "void main() {\n"
    "    vec3 n = normalize(v_normal);\n"
    "    float d = max(dot(n, -u_sun_dir), 0.0);\n"
    "    o_color = vec4(v_color * u_tint.rgb * (0.35 + 0.65 * d), u_tint.a);\n"
    "}\n";

static const char *LINE_VS =
    "layout(location = 0) in vec3 a_pos;\n"
    "uniform mat4 u_mvp;\n"
    "void main() { gl_Position = u_mvp * vec4(a_pos, 1.0); }\n";

static const char *LINE_FS =
    "uniform vec4 u_color;\n"
    "out vec4 o_color;\n"
    "void main() { o_color = u_color; }\n";

static GLuint compile_shader(GLenum type, const char *body) {
    GLuint sh = glCreateShader(type);
    const char *srcs[2] = {SHADER_HEADER, body};
    glShaderSource(sh, 2, srcs, NULL);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(sh, (GLsizei)sizeof log, NULL, log);
        fprintf(stderr, "shader compile failed:\n%s\n", log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

static GLuint link_program(const char *vs_body, const char *fs_body) {
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_body);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_body);
    if (!vs || !fs) {
        return 0;
    }
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(prog, (GLsizei)sizeof log, NULL, log);
        fprintf(stderr, "program link failed:\n%s\n", log);
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

bool renderer_init(Renderer *r) {
    r->lit_prog = link_program(LIT_VS, LIT_FS);
    r->line_prog = link_program(LINE_VS, LINE_FS);
    if (!r->lit_prog || !r->line_prog) {
        return false;
    }
    r->lit_mvp = glGetUniformLocation(r->lit_prog, "u_mvp");
    r->lit_model = glGetUniformLocation(r->lit_prog, "u_model");
    r->lit_sun = glGetUniformLocation(r->lit_prog, "u_sun_dir");
    r->lit_tint = glGetUniformLocation(r->lit_prog, "u_tint");
    r->line_mvp = glGetUniformLocation(r->line_prog, "u_mvp");
    r->line_color = glGetUniformLocation(r->line_prog, "u_color");

    glGenVertexArrays(1, &r->line_vao);
    glGenBuffers(1, &r->line_vbo);
    glBindVertexArray(r->line_vao);
    glBindBuffer(GL_ARRAY_BUFFER, r->line_vbo);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, (GLsizei)(3 * sizeof(float)), (const void *)0);
    glBindVertexArray(0);
    return true;
}

void renderer_shutdown(Renderer *r) {
    glDeleteBuffers(1, &r->line_vbo);
    glDeleteVertexArrays(1, &r->line_vao);
    glDeleteProgram(r->lit_prog);
    glDeleteProgram(r->line_prog);
}

Mesh renderer_upload(const Vertex *v, int count) {
    Mesh m = {0};
    m.count = count;
    glGenVertexArrays(1, &m.vao);
    glGenBuffers(1, &m.vbo);
    glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)count * sizeof(Vertex)), v, GL_STATIC_DRAW);
    GLsizei stride = (GLsizei)sizeof(Vertex);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (const void *)(uintptr_t)offsetof(Vertex, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (const void *)(uintptr_t)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, stride, (const void *)(uintptr_t)offsetof(Vertex, color));
    glBindVertexArray(0);
    return m;
}

void renderer_free_mesh(Mesh *m) {
    if (m->vbo) {
        glDeleteBuffers(1, &m->vbo);
    }
    if (m->vao) {
        glDeleteVertexArrays(1, &m->vao);
    }
    *m = (Mesh){0};
}

void renderer_begin(Renderer *r, int width, int height, const float view_proj[16]) {
    memcpy(r->view_proj, view_proj, sizeof r->view_proj);
    glViewport(0, 0, width, height);
    glClearColor(0.55f, 0.75f, 0.95f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
}

void renderer_draw(Renderer *r, const Mesh *m, const float model[16], const float tint[4]) {
    if (m->count == 0) {
        return;
    }
    float mvp[16];
    mat4_mul(mvp, r->view_proj, model);
    bool transparent = tint[3] < 0.999f;
    if (transparent) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
    }
    glUseProgram(r->lit_prog);
    glUniformMatrix4fv(r->lit_mvp, 1, GL_FALSE, mvp);
    glUniformMatrix4fv(r->lit_model, 1, GL_FALSE, model);
    glUniform3f(r->lit_sun, -0.40f, -0.82f, -0.41f);
    glUniform4f(r->lit_tint, tint[0], tint[1], tint[2], tint[3]);
    glBindVertexArray(m->vao);
    glDrawArrays(GL_TRIANGLES, 0, m->count);
    glBindVertexArray(0);
    if (transparent) {
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
    }
}

static void draw_lines(Renderer *r, GLenum mode, const float *xyz, int count, const float color[4]) {
    if (count < 2) {
        return;
    }
    bool transparent = color[3] < 0.999f;
    if (transparent) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    glUseProgram(r->line_prog);
    glUniformMatrix4fv(r->line_mvp, 1, GL_FALSE, r->view_proj);
    glUniform4f(r->line_color, color[0], color[1], color[2], color[3]);
    glBindVertexArray(r->line_vao);
    glBindBuffer(GL_ARRAY_BUFFER, r->line_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)count * 3u * sizeof(float)), xyz, GL_STREAM_DRAW);
    glDrawArrays(mode, 0, count);
    glBindVertexArray(0);
    if (transparent) {
        glDisable(GL_BLEND);
    }
}

void renderer_draw_line_strip(Renderer *r, const float *xyz, int count, const float color[4]) {
    draw_lines(r, GL_LINE_STRIP, xyz, count, color);
}

void renderer_draw_lines(Renderer *r, const float *xyz, int count, const float color[4]) {
    draw_lines(r, GL_LINES, xyz, count, color);
}
