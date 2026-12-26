#include "render/batch.h"
#include "render/gl.h"

#include <math.h>
#include <stddef.h>

enum {
    MAX_VERTICES = 16384, /* below 65536, for 16-bit indices */
    MAX_INDICES = MAX_VERTICES / 4 * 6,
    /* Rotating through a few buffers keeps old drivers from waiting on one
     * that the GPU is still reading. */
    BUFFERS = 4,
    BAR_SIZE = 64,
};

typedef struct {
    float x, y;
    uint16_t u, v; /* normalised */
    Color color;
} Vertex;

static const char VERTEX_SHADER[] =
    "attribute vec2 position;\n"
    "attribute vec2 uv;\n"
    "attribute vec4 color;\n"
    "uniform vec4 view;\n" /* scale.xy, offset.xy */
    "varying vec2 v_uv;\n"
    "varying lowp vec4 v_color;\n"
    "void main() {\n"
    "    gl_Position = vec4(position * view.xy + view.zw, 0.0, 1.0);\n"
    "    v_uv = uv;\n"
    "    v_color = color;\n"
    "}\n";

static const char FRAGMENT_SHADER[] = "uniform sampler2D atlas;\n"
                                      "varying vec2 v_uv;\n"
                                      "varying lowp vec4 v_color;\n"
                                      "void main() {\n"
                                      "    gl_FragColor = texture2D(atlas, v_uv) * v_color;\n"
                                      "}\n";

static struct {
    GLuint program, texture;
    GLint u_view;
    int atlas_width, atlas_height;
    uint16_t bar_u, bar_middle, bar_edge; /* texture coordinates */
    GLuint vbo[BUFFERS], ibo[BUFFERS];
    int buffer;
    Vertex vertices[MAX_VERTICES];
    uint16_t indices[MAX_INDICES];
    int vertex_count, index_count;
    View view;
    BatchStats stats, last_stats;
} b;

static uint16_t normalise(float texel, int size) { return (uint16_t)(texel * 65535 / size + 0.5f); }

/* The top right corner of the atlas holds a horizontal bar: opaque in the
 * middle, transparent at its top and bottom rows. Lines map their width across
 * it so bilinear filtering smooths their edges; solid shapes sample the opaque
 * middle. */
static GLuint make_texture(uint8_t *pixels, int width, int height) {
    for (int y = 0; y < BAR_SIZE; y++)
        SDL_memset(pixels + ((y + 1) * width - BAR_SIZE) * 4, y && y < BAR_SIZE - 1 ? 255 : 0,
                   BAR_SIZE * 4);
    b.atlas_width = width;
    b.atlas_height = height;
    b.bar_u = normalise(width - BAR_SIZE / 2.0f, width);
    b.bar_middle = normalise(BAR_SIZE / 2.0f, height);
    b.bar_edge = normalise(0.5f, height);
    GLuint texture;
    gl.GenTextures(1, &texture);
    gl.BindTexture(GL_TEXTURE_2D, texture);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    return texture;
}

bool batch_init(uint8_t *atlas, int width, int height) {
    static const char *const attributes[] = {"position", "uv", "color"};
    b.program = gl_program(VERTEX_SHADER, FRAGMENT_SHADER, attributes, 3);
    if (!b.program) return false;
    b.u_view = gl.GetUniformLocation(b.program, "view");
    gl.UseProgram(b.program);
    gl.Uniform1i(gl.GetUniformLocation(b.program, "atlas"), 0);
    b.texture = make_texture(atlas, width, height);
    gl.GenBuffers(BUFFERS, b.vbo);
    gl.GenBuffers(BUFFERS, b.ibo);
    for (int i = 0; i < BUFFERS; i++) {
        gl.BindBuffer(GL_ARRAY_BUFFER, b.vbo[i]);
        gl.BufferData(GL_ARRAY_BUFFER, sizeof b.vertices, NULL, GL_STREAM_DRAW);
        gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, b.ibo[i]);
        gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof b.indices, NULL, GL_STREAM_DRAW);
    }
    return gl.GetError() == GL_NO_ERROR;
}

void batch_shutdown(void) {
    gl.DeleteBuffers(BUFFERS, b.vbo);
    gl.DeleteBuffers(BUFFERS, b.ibo);
    gl.DeleteTextures(1, &b.texture);
    gl.DeleteProgram(b.program);
}

void batch_flush(void) {
    if (!b.index_count) return;
    b.buffer = (b.buffer + 1) % BUFFERS;
    gl.BindBuffer(GL_ARRAY_BUFFER, b.vbo[b.buffer]);
    gl.BufferData(GL_ARRAY_BUFFER, sizeof b.vertices, NULL, GL_STREAM_DRAW);
    gl.BufferSubData(GL_ARRAY_BUFFER, 0, b.vertex_count * (GLsizeiptr)sizeof(Vertex), b.vertices);
    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, b.ibo[b.buffer]);
    gl.BufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof b.indices, NULL, GL_STREAM_DRAW);
    gl.BufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, b.index_count * (GLsizeiptr)sizeof(uint16_t),
                     b.indices);
    gl.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                           (const void *)offsetof(Vertex, x));
    gl.VertexAttribPointer(1, 2, GL_UNSIGNED_SHORT, GL_TRUE, sizeof(Vertex),
                           (const void *)offsetof(Vertex, u));
    gl.VertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex),
                           (const void *)offsetof(Vertex, color));
    gl.DrawElements(GL_TRIANGLES, b.index_count, GL_UNSIGNED_SHORT, NULL);
    b.stats.draws++;
    b.stats.vertices += b.vertex_count;
    b.vertex_count = b.index_count = 0;
}

void batch_resume(void) {
    gl.UseProgram(b.program);
    gl.BindTexture(GL_TEXTURE_2D, b.texture);
}

void batch_begin(int width, int height) {
    float scale = SDL_min((float)width / VIEW_W, (float)height / VIEW_H);
    float half_w = width / scale / 2, half_h = height / scale / 2;
    b.view = (View){VIEW_W / 2 - half_w,
                    VIEW_H / 2 - half_h,
                    VIEW_W / 2 + half_w,
                    VIEW_H / 2 + half_h,
                    scale,
                    width,
                    height};
    b.stats = (BatchStats){0};

    gl.Viewport(0, 0, width, height);
    gl.Disable(GL_DEPTH_TEST);
    gl.Disable(GL_CULL_FACE);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.ClearColor(0, 0, 0, 1);
    gl.Clear(GL_COLOR_BUFFER_BIT);
    gl.ActiveTexture(GL_TEXTURE0);
    batch_resume();
    for (int i = 0; i < 3; i++) gl.EnableVertexAttribArray(i);
    gl.Uniform4f(b.u_view, 1 / half_w, -1 / half_h, -(VIEW_W / 2) / half_w, (VIEW_H / 2) / half_h);
}

void batch_end(void) {
    batch_flush();
    b.last_stats = b.stats;
}

const View *batch_view(void) { return &b.view; }
BatchStats batch_stats(void) { return b.last_stats; }

/* Reserves room and returns the vertices to fill in. */
static Vertex *reserve(int vertices, const uint8_t *indices, int index_count) {
    if (b.vertex_count + vertices > MAX_VERTICES || b.index_count + index_count > MAX_INDICES)
        batch_flush();
    for (int i = 0; i < index_count; i++)
        b.indices[b.index_count++] = (uint16_t)(b.vertex_count + indices[i]);
    Vertex *v = b.vertices + b.vertex_count;
    b.vertex_count += vertices;
    return v;
}

static const uint8_t QUAD[6] = {0, 1, 2, 0, 2, 3};

void batch_triangle(Vec2 p0, Vec2 p1, Vec2 p2, Color c0, Color c1, Color c2) {
    Vertex *v = reserve(3, QUAD, 3);
    v[0] = (Vertex){p0.x, p0.y, b.bar_u, b.bar_middle, c0};
    v[1] = (Vertex){p1.x, p1.y, b.bar_u, b.bar_middle, c1};
    v[2] = (Vertex){p2.x, p2.y, b.bar_u, b.bar_middle, c2};
}

void batch_quad(const Vec2 p[4], const Color c[4]) {
    Vertex *v = reserve(4, QUAD, 6);
    for (int i = 0; i < 4; i++) v[i] = (Vertex){p[i].x, p[i].y, b.bar_u, b.bar_middle, c[i]};
}

void batch_sprite(const Vec2 p[4], float left, float top, float right, float bottom, Color c) {
    uint16_t u0 = normalise(left, b.atlas_width), u1 = normalise(right, b.atlas_width);
    uint16_t v0 = normalise(top, b.atlas_height), v1 = normalise(bottom, b.atlas_height);
    Vertex *v = reserve(4, QUAD, 6);
    v[0] = (Vertex){p[0].x, p[0].y, u0, v0, c};
    v[1] = (Vertex){p[1].x, p[1].y, u1, v0, c};
    v[2] = (Vertex){p[2].x, p[2].y, u1, v1, c};
    v[3] = (Vertex){p[3].x, p[3].y, u0, v1, c};
}

void batch_dot(float x, float y, float size, Color c) {
    float h = size / 2;
    Vec2 p[4] = {{x - h, y - h}, {x + h, y - h}, {x + h, y + h}, {x - h, y + h}};
    Color colors[4] = {c, c, c, c};
    batch_quad(p, colors);
}

void batch_line(Vec2 p0, Vec2 p1, float width, Color c0, Color c1) {
    float dx = p1.x - p0.x, dy = p1.y - p0.y;
    float length = sqrtf(dx * dx + dy * dy);
    if (length < 1e-4f) {
        dx = 1;
        dy = 0;
    } else {
        dx /= length;
        dy /= length;
    }
    /* The quad extends half a window pixel beyond the line on each side. One
     * window pixel covers one texel, so opacity ramps from the texture's
     * transparent first row to its opaque rows over exactly one pixel. */
    float pixel = 1 / b.view.scale;
    float outer = SDL_max(width, pixel) / 2 + pixel / 2;
    float nx = -dy * outer, ny = dx * outer;
    float centre = SDL_min(0.5f + outer / pixel, BAR_SIZE / 2.0f);
    uint16_t middle = normalise(centre, b.atlas_height);
    static const uint8_t STRIP[12] = {0, 1, 2, 0, 2, 3, 3, 2, 4, 3, 4, 5};
    Vertex *v = reserve(6, STRIP, 12);
    v[0] = (Vertex){p0.x + nx, p0.y + ny, b.bar_u, b.bar_edge, c0};
    v[1] = (Vertex){p1.x + nx, p1.y + ny, b.bar_u, b.bar_edge, c1};
    v[2] = (Vertex){p1.x, p1.y, b.bar_u, middle, c1};
    v[3] = (Vertex){p0.x, p0.y, b.bar_u, middle, c0};
    v[4] = (Vertex){p1.x - nx, p1.y - ny, b.bar_u, b.bar_edge, c1};
    v[5] = (Vertex){p0.x - nx, p0.y - ny, b.bar_u, b.bar_edge, c0};
}
