/* OpenGL entry points: the subset shared by OpenGL 2.1, OpenGL ES 2.0 and WebGL 1.
 *
 * Everything is called through the `gl` table, so nothing outside that subset
 * can creep in unnoticed, and no loader library is needed. */
#ifndef BREEZE_GL_H
#define BREEZE_GL_H

#include <SDL.h>
#include <stdbool.h>
#ifdef BREEZE_GLES2
#include <SDL_opengles2.h>
#define GLAPI_CALL GL_APIENTRY
#else
#include <SDL_opengl.h>
#define GLAPI_CALL APIENTRY
#endif

/* X(return type, name, parameters) */
#define GL_REQUIRED(X)                                                                             \
    X(void, ActiveTexture, (GLenum))                                                               \
    X(void, AttachShader, (GLuint, GLuint))                                                        \
    X(void, BindAttribLocation, (GLuint, GLuint, const char *))                                    \
    X(void, BindBuffer, (GLenum, GLuint))                                                          \
    X(void, BindTexture, (GLenum, GLuint))                                                         \
    X(void, BlendFunc, (GLenum, GLenum))                                                           \
    X(void, BufferData, (GLenum, GLsizeiptr, const void *, GLenum))                                \
    X(void, BufferSubData, (GLenum, GLintptr, GLsizeiptr, const void *))                           \
    X(void, Clear, (GLbitfield))                                                                   \
    X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))                                      \
    X(void, CompileShader, (GLuint))                                                               \
    X(void, CopyTexImage2D, (GLenum, GLint, GLenum, GLint, GLint, GLsizei, GLsizei, GLint))        \
    X(void, CopyTexSubImage2D, (GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei))      \
    X(GLuint, CreateProgram, (void))                                                               \
    X(GLuint, CreateShader, (GLenum))                                                              \
    X(void, DeleteBuffers, (GLsizei, const GLuint *))                                              \
    X(void, DeleteProgram, (GLuint))                                                               \
    X(void, DeleteShader, (GLuint))                                                                \
    X(void, DeleteTextures, (GLsizei, const GLuint *))                                             \
    X(void, Disable, (GLenum))                                                                     \
    X(void, DisableVertexAttribArray, (GLuint))                                                    \
    X(void, DrawArrays, (GLenum, GLint, GLsizei))                                                  \
    X(void, DrawElements, (GLenum, GLsizei, GLenum, const void *))                                 \
    X(void, Enable, (GLenum))                                                                      \
    X(void, EnableVertexAttribArray, (GLuint))                                                     \
    X(void, GenBuffers, (GLsizei, GLuint *))                                                       \
    X(void, GenTextures, (GLsizei, GLuint *))                                                      \
    X(GLenum, GetError, (void))                                                                    \
    X(void, GetIntegerv, (GLenum, GLint *))                                                        \
    X(void, GetProgramInfoLog, (GLuint, GLsizei, GLsizei *, char *))                               \
    X(void, GetProgramiv, (GLuint, GLenum, GLint *))                                               \
    X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, char *))                                \
    X(void, GetShaderiv, (GLuint, GLenum, GLint *))                                                \
    X(const GLubyte *, GetString, (GLenum))                                                        \
    X(GLint, GetUniformLocation, (GLuint, const char *))                                           \
    X(void, LinkProgram, (GLuint))                                                                 \
    X(void, PixelStorei, (GLenum, GLint))                                                          \
    X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *))                  \
    X(void, ShaderSource, (GLuint, GLsizei, const char *const *, const GLint *))                   \
    X(void, TexImage2D,                                                                            \
      (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *))               \
    X(void, TexParameteri, (GLenum, GLenum, GLint))                                                \
    X(void, TexSubImage2D,                                                                         \
      (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *))               \
    X(void, Uniform1i, (GLint, GLint))                                                             \
    X(void, Uniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat))                                \
    X(void, UseProgram, (GLuint))                                                                  \
    X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *))        \
    X(void, Viewport, (GLint, GLint, GLsizei, GLsizei))

typedef struct {
#define X(ret, name, params) ret(GLAPI_CALL *name) params;
    GL_REQUIRED(X)
#undef X
} GlApi;

extern GlApi gl;

/* Fills `gl` for the current context. Returns false if a required entry point
 * is missing. */
bool gl_load(void);

/* Compiles a program from sources without a #version line, with attributes
 * bound to locations 0, 1, ... in the given order. Returns 0 on failure. */
GLuint gl_program(const char *vertex, const char *fragment, const char *const *attributes,
                  int attribute_count);

#endif
