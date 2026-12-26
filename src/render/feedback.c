#include "render/feedback.h"

#include "render/batch.h"
#include "render/gl.h"

#include <math.h>

static const char VERTEX_SHADER[] = "attribute vec2 position;\n"
                                    "attribute vec2 uv;\n"
                                    "varying vec2 v_uv;\n"
                                    "void main() {\n"
                                    "    gl_Position = vec4(position, 0.0, 1.0);\n"
                                    "    v_uv = uv;\n"
                                    "}\n";

/* The strongest channel of a CRY colour is its intensity, so scaling all three
 * by the change in that keeps the hue, as the Jaguar's blitter did. Black stays
 * black, sparing the player full-screen flashes. */
static const char FRAGMENT_SHADER[] =
    "uniform sampler2D image;\n"
    "uniform vec4 light;\n"
    "varying vec2 v_uv;\n"
    "void main() {\n"
    "    vec3 c = texture2D(image, v_uv).rgb;\n"
    "    float i = max(max(c.r, c.g), max(c.b, 0.004));\n"
    "    gl_FragColor = vec4(c * (clamp(i + light.x, 0.0, 1.0) / i), 1.0);\n"
    "}\n";

static struct {
    GLuint program, texture, vbo;
    GLint u_light;
    int width, height; /* of the texture */
} f;

bool feedback_init(void) {
    static const char *const attributes[] = {"position", "uv"};
    f.program = gl_program(VERTEX_SHADER, FRAGMENT_SHADER, attributes, 2);
    if (!f.program) return false;
    f.u_light = gl.GetUniformLocation(f.program, "light");
    gl.UseProgram(f.program);
    gl.Uniform1i(gl.GetUniformLocation(f.program, "image"), 0);
    gl.GenBuffers(1, &f.vbo);
    gl.GenTextures(1, &f.texture);
    gl.BindTexture(GL_TEXTURE_2D, f.texture);
    /* Sizes other than powers of two require exactly these modes on ES 2.0. */
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return gl.GetError() == GL_NO_ERROR;
}

void feedback_shutdown(void) {
    gl.DeleteBuffers(1, &f.vbo);
    gl.DeleteTextures(1, &f.texture);
    gl.DeleteProgram(f.program);
}

void feedback_capture(void) {
    int width = batch_view()->width, height = batch_view()->height;
    batch_flush();
    gl.BindTexture(GL_TEXTURE_2D, f.texture);
    if (width != f.width || height != f.height) {
        gl.CopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, width, height, 0);
        f.width = width;
        f.height = height;
    } else {
        gl.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
    }
    batch_resume();
}

void feedback_draw(float zoom_x, float zoom_y, float angle, float light) {
    if (!f.width) return;
    float s = sinf(angle * 6.2831853f / 256), c = cosf(angle * 6.2831853f / 256);
    float w = (float)f.width, h = (float)f.height;
    float v[4][4];
    for (int i = 0; i < 4; i++) {
        float x = i & 1 ? 1.0f : -1.0f, y = i & 2 ? 1.0f : -1.0f;
        float px = x * w / 2 / zoom_x, py = y * h / 2 / zoom_y;
        v[i][0] = x;
        v[i][1] = y;
        v[i][2] = 0.5f + (px * c - py * s) / w;
        v[i][3] = 0.5f + (px * s + py * c) / h;
    }
    batch_flush();
    gl.UseProgram(f.program);
    gl.Uniform4f(f.u_light, light, 0, 0, 0);
    gl.BindTexture(GL_TEXTURE_2D, f.texture);
    gl.BindBuffer(GL_ARRAY_BUFFER, f.vbo);
    gl.BufferData(GL_ARRAY_BUFFER, sizeof v, v, GL_STREAM_DRAW);
    gl.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, (const void *)0);
    gl.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, (const void *)8);
    gl.DisableVertexAttribArray(2);
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    gl.EnableVertexAttribArray(2);
    batch_resume();
}

static struct {
    bool active;
    uint32_t tick;
} melt;

bool feedback_melt(uint32_t tick, float spin, float fade) {
    int ticks = (int)(tick - melt.tick);
    if (ticks < 0) ticks = -ticks; /* some callers count down */
    melt.tick = tick;
    if (!melt.active) {
        melt.active = true;
        return true;
    }
    if (ticks > 4) ticks = 4;
    float zoom = powf(1.01f, (float)ticks);
    feedback_draw(zoom, zoom, spin * ticks, -fade * ticks / 255);
    if (ticks) feedback_capture();
    return false;
}

void feedback_melt_end(void) { melt.active = false; }
