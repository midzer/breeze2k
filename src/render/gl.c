#include "render/gl.h"

GlApi gl;

bool gl_load(void) {
    bool ok = true;
    /* Copying through memcpy avoids ISO C's object/function pointer cast. */
#define X(ret, name, params)                                                                       \
    {                                                                                              \
        void *p = SDL_GL_GetProcAddress("gl" #name);                                               \
        SDL_memcpy(&gl.name, &p, sizeof p);                                                        \
        if (!p) {                                                                                  \
            SDL_Log("OpenGL function gl%s is missing", #name);                                     \
            ok = false;                                                                            \
        }                                                                                          \
    }
    GL_REQUIRED(X)
#undef X
    return ok;
}

static GLuint compile(GLenum type, const char *source) {
#ifdef BREEZE_GLES2
    const char *header = "#version 100\n"
                         "#ifdef GL_FRAGMENT_PRECISION_HIGH\n" /* medium cannot address the atlas */
                         "precision highp float;\n"
                         "#else\n"
                         "precision mediump float;\n"
                         "#endif\n";
#else
    const char *header = "#version 120\n#define highp\n#define mediump\n#define lowp\n";
#endif
    const char *parts[] = {header, source};
    GLuint shader = gl.CreateShader(type);
    gl.ShaderSource(shader, 2, parts, NULL);
    gl.CompileShader(shader);
    GLint ok = 0;
    gl.GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = "";
        gl.GetShaderInfoLog(shader, sizeof log, NULL, log);
        SDL_Log("Shader compilation failed: %s", log);
        gl.DeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint gl_program(const char *vertex, const char *fragment, const char *const *attributes,
                  int attribute_count) {
    GLuint vs = compile(GL_VERTEX_SHADER, vertex);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fragment);
    GLuint program = 0;
    if (vs && fs) {
        program = gl.CreateProgram();
        gl.AttachShader(program, vs);
        gl.AttachShader(program, fs);
        for (int i = 0; i < attribute_count; i++) gl.BindAttribLocation(program, i, attributes[i]);
        gl.LinkProgram(program);
        GLint ok = 0;
        gl.GetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[1024] = "";
            gl.GetProgramInfoLog(program, sizeof log, NULL, log);
            SDL_Log("Program link failed: %s", log);
            gl.DeleteProgram(program);
            program = 0;
        }
    }
    if (vs) gl.DeleteShader(vs);
    if (fs) gl.DeleteShader(fs);
    return program;
}
