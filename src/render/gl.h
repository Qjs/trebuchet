#ifndef TREB_RENDER_GL_H
#define TREB_RENDER_GL_H

#include <stdbool.h>

#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <SDL3/SDL_opengl.h>

/* GL > 1.1 entry points, loaded at runtime through SDL_GL_GetProcAddress.
 * GL 1.1 functions (glClear, glViewport, glDrawArrays, ...) come from libGL. */
#define TREB_GL_FUNCS(X)                                       \
    X(PFNGLCREATESHADERPROC, glCreateShader)                   \
    X(PFNGLSHADERSOURCEPROC, glShaderSource)                   \
    X(PFNGLCOMPILESHADERPROC, glCompileShader)                 \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv)                     \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog)           \
    X(PFNGLDELETESHADERPROC, glDeleteShader)                   \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram)                 \
    X(PFNGLATTACHSHADERPROC, glAttachShader)                   \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram)                     \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv)                   \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog)         \
    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram)                 \
    X(PFNGLUSEPROGRAMPROC, glUseProgram)                       \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation)       \
    X(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv)           \
    X(PFNGLUNIFORM3FPROC, glUniform3f)                         \
    X(PFNGLUNIFORM4FPROC, glUniform4f)                         \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays)             \
    X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray)             \
    X(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays)       \
    X(PFNGLGENBUFFERSPROC, glGenBuffers)                       \
    X(PFNGLBINDBUFFERPROC, glBindBuffer)                       \
    X(PFNGLBUFFERDATAPROC, glBufferData)                       \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers)                 \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer)

#define TREB_GL_DECLARE(type, name) extern type treb_##name;
TREB_GL_FUNCS(TREB_GL_DECLARE)
#undef TREB_GL_DECLARE

#define glCreateShader treb_glCreateShader
#define glShaderSource treb_glShaderSource
#define glCompileShader treb_glCompileShader
#define glGetShaderiv treb_glGetShaderiv
#define glGetShaderInfoLog treb_glGetShaderInfoLog
#define glDeleteShader treb_glDeleteShader
#define glCreateProgram treb_glCreateProgram
#define glAttachShader treb_glAttachShader
#define glLinkProgram treb_glLinkProgram
#define glGetProgramiv treb_glGetProgramiv
#define glGetProgramInfoLog treb_glGetProgramInfoLog
#define glDeleteProgram treb_glDeleteProgram
#define glUseProgram treb_glUseProgram
#define glGetUniformLocation treb_glGetUniformLocation
#define glUniformMatrix4fv treb_glUniformMatrix4fv
#define glUniform3f treb_glUniform3f
#define glUniform4f treb_glUniform4f
#define glGenVertexArrays treb_glGenVertexArrays
#define glBindVertexArray treb_glBindVertexArray
#define glDeleteVertexArrays treb_glDeleteVertexArrays
#define glGenBuffers treb_glGenBuffers
#define glBindBuffer treb_glBindBuffer
#define glBufferData treb_glBufferData
#define glDeleteBuffers treb_glDeleteBuffers
#define glEnableVertexAttribArray treb_glEnableVertexAttribArray
#define glVertexAttribPointer treb_glVertexAttribPointer
#endif

/* Must be called with a current GL context. Returns false if an entry point is missing. */
bool gl_load(void);

#endif
