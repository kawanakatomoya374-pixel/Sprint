/* _gl: a small graphics pipeline in software, for what love.graphics does beyond the calls of gfx2d.inc: shaders, stencil and depth buffers,
 * colour masks, face culling, several render targets at once, textures of other formats and kinds (arrays, cubes, volumes, mipmaps).
 *
 * Three kinds of object:
 *   tex       pictures of any format, with layers and mipmaps; also depth/stencil buffers
 *   shader    a compiled vertex and/or pixel stage with its uniforms (the compiler is glsl.inc, the interpreter gl_run.inc)
 *   renderer  the state, and the drawing calls. It has the drawing methods of a gfx canvas, so that the love module can draw on either
 *
 * Triangles go through a vertex stage, clipping, and blocks of 8 x 8 pixels (= LANES) through a pixel stage, the stencil and depth tests and
 * blending in floating point. Coordinates are kept to 1/256 of a pixel, and a pixel belongs to a triangle by the top-left rule. */
#include <math.h>
#include <setjmp.h>
#include <stdarg.h>
#include "canvas.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wfloat-equal"
#pragma GCC diagnostic ignored "-Wswitch-default"
#pragma GCC diagnostic ignored "-Wswitch-enum"
#pragma GCC diagnostic ignored "-Wcast-align"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#pragma GCC diagnostic ignored "-Wunknown-pragmas"
#ifndef __clang__
#pragma GCC diagnostic ignored "-Wjump-misses-init"
#pragma GCC diagnostic ignored "-Wbad-function-cast"
#endif
#endif
#if defined(__clang__)
#define LOOP_HINT _Pragma("clang loop vectorize(assume_safety)")
#define FAST_FN
#else
#define LOOP_HINT _Pragma("GCC ivdep")
#define FAST_FN __attribute__((optimize("O3", "no-math-errno", "no-trapping-math")))
#endif

#include "glsl.inc"

/* ---------------------------------------------------------------- */
/* textures                                                          */
/* ---------------------------------------------------------------- */
typedef enum Fmt {
    F_RGBA8, F_SRGBA8, F_R8, F_RG8, F_LA8, F_RGBA4,      /* kept as 0xAARRGGBB */
    F_RGB5A1, F_RGB565, F_RGB10A2, F_RG11B10F, F_R16, F_RG16, F_RGBA16, F_R16F, F_RG16F, F_RGBA16F, F_R32F, F_RG32F, F_RGBA32F,      /* as four floats */
    F_STENCIL8, F_DEPTH16, F_DEPTH24, F_DEPTH32F, F_DEPTH24S8, F_DEPTH32FS8,      /* a float and a byte */
    F_COUNT
} Fmt;
static const char *const fmt_names[F_COUNT] = {"rgba8", "srgba8", "r8", "rg8", "la8", "rgba4", "rgb5a1", "rgb565", "rgb10a2", "rg11b10f", "r16", "rg16", "rgba16", "r16f", "rg16f",
    "rgba16f", "r32f", "rg32f", "rgba32f", "stencil8", "depth16", "depth24", "depth32f", "depth24stencil8", "depth32fstencil8"};
static const uint8_t fmt_size[F_COUNT] = {4, 4, 1, 2, 2, 2, 2, 2, 4, 4, 2, 4, 8, 2, 4, 8, 4, 8, 16, 1, 2, 4, 4, 4, 8};
enum { ST_ARGB, ST_FLOAT, ST_DEPTH };
static int fmt_store(int f) { return f <= F_RGBA4 ? ST_ARGB : f <= F_RGBA32F ? ST_FLOAT : ST_DEPTH; }

typedef struct Level { int w, h, d; size_t at; } Level;      /* d: depth of a volume, layers of an array, 6 for a cube */
typedef struct Tex {
    int dim;            /* 0 = 2D, 1 = array, 2 = cube, 3 = volume */
    int fmt, store, w, h, d, levels;
    size_t count;       /* pixels in all levels */
    Sampler samp;
    Level lv[16];
    float *z;
    uint8_t *s;
    struct { uint32_t *px; float *f; } u;      /* the pixels, right behind this: one or the other */
    GTex *gpu;
} Tex;

static int arg_num(VM *vm, SpValue v, double *out) {
    if (v.type == T_INT) *out = (double)v.as.i;
    else if (v.type == T_FLOAT) *out = v.as.f;
    else if (v.type == T_BOOL) *out = sp_truthy(v);
    else if (!vm->lua || !lua_number(v, out)) return vm_set_error(vm, E_TYPE, "expected a number, not %s", type_name(v));
    return 0;
}
static int arg_int(VM *vm, SpValue v, int lo, int hi, int *out) {
    double d = 0.0;
    if (arg_num(vm, v, &d)) return 1;
    if (!(d >= lo && d <= hi)) return vm_set_error(vm, E_VALUE, "%g is out of range (%d to %d)", d, lo, hi);
    *out = (int)d;
    return 0;
}
static int no_memory(VM *vm) { return vm_set_error(vm, E_MEMORY, "out of memory"); }

static float half_float(uint32_t h) {
    const int e = (int)(h >> 10 & 31), m = (int)(h & 1023);
    const float v = e == 0 ? ldexpf((float)m, -24) : e == 31 ? (m ? NAN : INFINITY) : ldexpf((float)(m + 1024), e - 25);
    return h & 0x8000 ? -v : v;
}
static uint32_t float_half(float v) {
    Cell c;
    c.f = v;
    const uint32_t s = c.u >> 16 & 0x8000, a = c.u & 0x7fffffff;
    if (a > 0x7f800000) return s | 0x7e00;
    if (a >= 0x47800000) return s | 0x7c00;
    if (a < 0x38800000) { const float m = fabsf(v) * 16777216.0f; return s | (uint32_t)lrintf(m); }
    const uint32_t r = (a - 0x38000000) >> 13, low = a & 0x1fff;
    return s | (r + (low > 0x1000 || (low == 0x1000 && (r & 1))));
}
/* unsigned small floats of rg11b10f: bits of mantissa 6 or 5 */
static float small_float(uint32_t v, int mb) { return half_float(v << (10 - mb)); }
static uint32_t float_small(float v, int mb) { const uint32_t h = v > 0.0f ? float_half(v) : 0; return h >= 0x7c00 && isfinite(v) ? 0x7bffu >> (10 - mb) : h >> (10 - mb); }
static float clamp01(float v) { return v > 0.0f ? v < 1.0f ? v : 1.0f : 0.0f; }
static uint32_t unorm(float v, uint32_t max) { return (uint32_t)(clamp01(v) * (float)max + 0.5f); }
static float to_srgb(float c) { return c < 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1.0f / 2.4f) - 0.055f; }
static float from_srgb(float c) { return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
static float srgb_table[256];
static void put_le(uint8_t *b, uint64_t v, int n) { for (int i = 0; i < n; i++) b[i] = (uint8_t)(v >> (8 * i)); }
static uint64_t get_le(const uint8_t *b, int n) { uint64_t v = 0; for (int i = 0; i < n; i++) v |= (uint64_t)b[i] << (8 * i); return v; }
/* a pixel as the bytes LÖVE keeps in memory */
static void px_bytes(int fmt, const float *v, uint8_t *b) {
    Cell c;
    switch (fmt) {
        case F_RGBA8: case F_SRGBA8: for (int i = 0; i < 4; i++) b[i] = (uint8_t)unorm(v[i], 255); break;
        case F_R8: b[0] = (uint8_t)unorm(v[0], 255); break;
        case F_RG8: b[0] = (uint8_t)unorm(v[0], 255); b[1] = (uint8_t)unorm(v[1], 255); break;
        case F_LA8: b[0] = (uint8_t)unorm(v[0], 255); b[1] = (uint8_t)unorm(v[3], 255); break;
        case F_RGBA4: put_le(b, unorm(v[0], 15) << 12 | unorm(v[1], 15) << 8 | unorm(v[2], 15) << 4 | unorm(v[3], 15), 2); break;
        case F_RGB5A1: put_le(b, unorm(v[0], 31) << 11 | unorm(v[1], 31) << 6 | unorm(v[2], 31) << 1 | unorm(v[3], 1), 2); break;
        case F_RGB565: put_le(b, unorm(v[0], 31) << 11 | unorm(v[1], 63) << 5 | unorm(v[2], 31), 2); break;
        case F_RGB10A2: put_le(b, unorm(v[0], 1023) | unorm(v[1], 1023) << 10 | unorm(v[2], 1023) << 20 | unorm(v[3], 3) << 30, 4); break;
        case F_RG11B10F: put_le(b, float_small(v[0], 6) | float_small(v[1], 6) << 11 | float_small(v[2], 5) << 22, 4); break;
        case F_R16: case F_RG16: case F_RGBA16: for (int i = 0; i < fmt_size[fmt] / 2; i++) put_le(b + 2 * i, unorm(v[i], 65535), 2); break;
        case F_R16F: case F_RG16F: case F_RGBA16F: for (int i = 0; i < fmt_size[fmt] / 2; i++) put_le(b + 2 * i, float_half(v[i]), 2); break;
        default: for (int i = 0; i < fmt_size[fmt] / 4; i++) { c.f = v[i]; put_le(b + 4 * i, c.u, 4); }
    }
}
static void px_value(int fmt, const uint8_t *b, float *v) {
    Cell c;
    v[0] = v[1] = v[2] = 0.0f; v[3] = 1.0f;
    const uint32_t w = (uint32_t)get_le(b, fmt_size[fmt] < 4 ? fmt_size[fmt] : 4);
    switch (fmt) {
        case F_RGBA8: case F_SRGBA8: for (int i = 0; i < 4; i++) v[i] = (float)b[i] / 255.0f; break;
        case F_R8: v[0] = (float)b[0] / 255.0f; break;
        case F_RG8: v[0] = (float)b[0] / 255.0f; v[1] = (float)b[1] / 255.0f; break;
        case F_LA8: v[0] = v[1] = v[2] = (float)b[0] / 255.0f; v[3] = (float)b[1] / 255.0f; break;
        case F_RGBA4: for (int i = 0; i < 4; i++) v[i] = (float)(w >> (12 - 4 * i) & 15) / 15.0f; break;
        case F_RGB5A1: for (int i = 0; i < 3; i++) v[i] = (float)(w >> (11 - 5 * i) & 31) / 31.0f; v[3] = (float)(w & 1); break;
        case F_RGB565: v[0] = (float)(w >> 11 & 31) / 31.0f; v[1] = (float)(w >> 5 & 63) / 63.0f; v[2] = (float)(w & 31) / 31.0f; break;
        case F_RGB10A2: for (int i = 0; i < 3; i++) v[i] = (float)(w >> (10 * i) & 1023) / 1023.0f; v[3] = (float)(w >> 30) / 3.0f; break;
        case F_RG11B10F: v[0] = small_float(w & 2047, 6); v[1] = small_float(w >> 11 & 2047, 6); v[2] = small_float(w >> 22, 5); break;
        case F_R16: case F_RG16: case F_RGBA16: for (int i = 0; i < fmt_size[fmt] / 2; i++) v[i] = (float)get_le(b + 2 * i, 2) / 65535.0f; break;
        case F_R16F: case F_RG16F: case F_RGBA16F: for (int i = 0; i < fmt_size[fmt] / 2; i++) v[i] = half_float((uint32_t)get_le(b + 2 * i, 2)); break;
        default: for (int i = 0; i < fmt_size[fmt] / 4; i++) { c.u = (uint32_t)get_le(b + 4 * i, 4); v[i] = c.f; }
    }
}
static uint32_t argb_of(const float *v) { return unorm(v[3], 255) << 24 | unorm(v[0], 255) << 16 | unorm(v[1], 255) << 8 | unorm(v[2], 255); }
static void argb_to(uint32_t p, float *v) { v[0] = (float)(p >> 16 & 255) / 255.0f; v[1] = (float)(p >> 8 & 255) / 255.0f; v[2] = (float)(p & 255) / 255.0f; v[3] = (float)(p >> 24) / 255.0f; }
/* a value as the format can hold it */
static void quantise(int fmt, float *v) {
    uint8_t b[16];
    if (fmt == F_RGBA32F || fmt == F_RGBA8) return;
    px_bytes(fmt, v, b);
    px_value(fmt, b, v);
}
/* stored pixels: read as they are (srgba8 stays encoded) */
static void tex_get(const Tex *t, size_t at, float *v) {
    if (t->store == ST_ARGB) argb_to(t->u.px[at], v);
    else if (t->store == ST_FLOAT) memcpy(v, &t->u.f[at * 4], 4 * sizeof *v);
    else { v[0] = v[1] = v[2] = t->z[at]; v[3] = 1.0f; }
}
static void tex_put(Tex *t, size_t at, float *v) {
    quantise(t->fmt, v);
    if (t->store == ST_ARGB) t->u.px[at] = argb_of(v);
    else if (t->store == ST_FLOAT) memcpy(&t->u.f[at * 4], v, 4 * sizeof *v);
    else t->z[at] = clamp01(v[0]);
}

static const NativeClass tex_class;
static void tex_sync(Tex *t, int write);
static void pic_sync(Canvas *c, Tex *t, int write);
static Tex *tex_peek(SpValue v) { return v.type == T_NATIVE && AS_NATIVE(v)->cls == &tex_class ? (Tex *)AS_NATIVE(v)->data : NULL; }
#define TEX() Tex *t = tex_peek(argv[0]); (void)argc; (void)ret; if (!t) return vm_set_error(vm, E_TYPE, "expected a texture, not %s", type_name(argv[0]))

static int arg_fmt(VM *vm, SpValue v, int *out) {
    if (v.type == T_STRING) for (int i = 0; i < F_COUNT; i++) if (strcmp(AS_STR(v)->dp, fmt_names[i]) == 0) { *out = i; return 0; }
    return vm_set_error(vm, E_VALUE, "unknown pixel format");
}
/* tex(kind, format, w, h, layers, levels): all zero (depth: 1) */
static int g_tex(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int dim = 0, fmt = 0, w = 0, h = 0, d = 0, n = 0;
    if (arg_int(vm, argv[0], 0, 3, &dim) || arg_fmt(vm, argv[1], &fmt) || arg_int(vm, argv[2], 1, 16384, &w) || arg_int(vm, argv[3], 1, 16384, &h) || arg_int(vm, argv[4], 1, 2048, &d)
        || arg_int(vm, argv[5], 1, 15, &n)) return 1;
    Tex k;
    memset(&k, 0, sizeof k);
    if (dim == 0) d = 1;
    if (dim == 2) d = 6;
    k.dim = dim; k.fmt = fmt; k.store = fmt_store(fmt); k.w = w; k.h = h; k.d = d;
    for (int i = 0; i < n; i++) {
        Level *l = &k.lv[k.levels++];
        l->w = w >> i ? w >> i : 1; l->h = h >> i ? h >> i : 1; l->d = dim == 3 ? (d >> i ? d >> i : 1) : d;
        l->at = k.count;
        k.count += (size_t)l->w * (size_t)l->h * (size_t)l->d;
        if (l->w == 1 && l->h == 1 && (dim != 3 || l->d == 1)) break;
    }
    if (k.count > ((size_t)1 << 27)) return vm_set_error(vm, E_VALUE, "texture too large");
    const size_t bytes = k.count * (k.store == ST_ARGB ? 4 : k.store == ST_FLOAT ? 16 : 5) + 16;
    SNativeObj *o = vm_new_native_obj(vm, &tex_class, sizeof(Tex) + bytes);
    Tex *t = (Tex *)o->data;
    *t = k;
    t->u.px = (uint32_t *)(void *)(t + 1); t->u.f = (float *)(void *)(t + 1);
    if (k.store == ST_DEPTH) {
        t->z = t->u.f;
        t->s = (uint8_t *)(t->u.f + k.count);
        for (size_t i = 0; i < k.count; i++) t->z[i] = 1.0f;
    } else if (fmt != F_RGBA8 && fmt != F_SRGBA8 && fmt != F_RGBA32F) for (size_t i = 0; i < k.count; i++) { float v[4] = {0}; tex_put(t, i, v); }
    *ret = v_obj(T_NATIVE, o);
    return 0;
}
static int ints_out(VM *vm, SpValue *ret, const int *v, int n) {
    SArray *a = vm_new_array(vm, (size_t)n);
    *ret = v_obj(T_ARRAY, a);
    for (int i = 0; i < n; i++) if (array_push(vm, a, v_int(v[i]))) return 1;
    return 0;
}
static int tm_size(VM *vm, int argc, SpValue *argv, SpValue *ret) {      /* size([level]): [w, h, layers] */
    TEX();
    int l = 0;
    if (argc > 1 && arg_int(vm, argv[1], 0, t->levels - 1, &l)) return 1;
    return ints_out(vm, ret, (int[]){t->lv[l].w, t->lv[l].h, t->lv[l].d}, 3);
}
static int tm_width(VM *vm, int argc, SpValue *argv, SpValue *ret) { TEX(); *ret = v_int(t->w); return 0; }
static int tm_height(VM *vm, int argc, SpValue *argv, SpValue *ret) { TEX(); *ret = v_int(t->h); return 0; }
static int tm_levels(VM *vm, int argc, SpValue *argv, SpValue *ret) { TEX(); *ret = v_int(t->levels); return 0; }
static int tm_format(VM *vm, int argc, SpValue *argv, SpValue *ret) { TEX(); *ret = v_obj(T_STRING, vm_new_string(vm, fmt_names[t->fmt], strlen(fmt_names[t->fmt]))); return 0; }
static int tm_set_sampler(VM *vm, int argc, SpValue *argv, SpValue *ret) { TEX(); tex_sync(t, 2); return sampler_args(vm, argv + 1, &t->samp); }
static int spot(VM *vm, const Tex *t, SpValue *argv, size_t *at) {      /* x, y[, layer, level] */
    int x = 0, y = 0, z = 0, l = 0;
    if (arg_int(vm, argv[2], 0, t->levels - 1 + (t->levels == 0), &l) || arg_int(vm, argv[0], 0, t->lv[l].w - 1, &x) || arg_int(vm, argv[1], 0, t->lv[l].h - 1, &y) || arg_int(vm, argv[3], 0, t->lv[l].d - 1, &z)) return 1;
    *at = t->lv[l].at + ((size_t)z * (size_t)t->lv[l].h + (size_t)y) * (size_t)t->lv[l].w + (size_t)x;
    return 0;
}
static int tm_get(VM *vm, int argc, SpValue *argv, SpValue *ret) {      /* get(x, y): [r, g, b, a] */
    TEX();
    size_t at = 0;
    float v[4];
    if (spot(vm, t, (SpValue[]){argv[1], argv[2], v_int(0), v_int(0)}, &at)) return 1;
    tex_sync(t, 0);
    tex_get(t, at, v);
    SArray *a = vm_new_array(vm, 4);
    *ret = v_obj(T_ARRAY, a);
    static const uint16_t full[F_COUNT][4] = {[F_SRGBA8] = {255, 255, 255, 255}, [F_R8] = {255}, [F_RG8] = {255, 255}, [F_LA8] = {255, 255, 255, 255}, [F_RGBA4] = {15, 15, 15, 15}, [F_RGB5A1] = {31, 31, 31, 1},
        [F_RGB565] = {31, 63, 31}, [F_RGB10A2] = {1023, 1023, 1023, 3}, [F_R16] = {65535}, [F_RG16] = {65535, 65535}, [F_RGBA16] = {65535, 65535, 65535, 65535}};
    for (int i = 0; i < 4; i++) {      /* whole steps as exact as a double can say it */
        const double m = full[t->fmt][i], x = (double)v[i];
        if (array_push(vm, a, v_float(m > 0.0 ? floor(x * m + 0.5) / m : x))) return 1;
    }
    return 0;
}
static int tm_set(VM *vm, int argc, SpValue *argv, SpValue *ret) {      /* set(x, y, r, g, b, a) */
    TEX();
    size_t at = 0;
    float v[4];
    if (spot(vm, t, (SpValue[]){argv[1], argv[2], v_int(0), v_int(0)}, &at)) return 1;
    for (int i = 0; i < 4; i++) { double d = 0.0; if (arg_num(vm, argv[3 + i], &d)) return 1; v[i] = (float)d; }
    tex_sync(t, 1);
    tex_put(t, at, v);
    return 0;
}
/* what copies move: a rectangle of a canvas or of a layer of a texture */
typedef struct Area { Canvas *c; Tex *t; int w, h; size_t at; int z, l; } Area;
static int area(VM *vm, SpValue o, SpValue layer, SpValue level, Area *r) {
    int z = 0, l = 0;
    r->c = canvas_raw(o);
    r->t = tex_peek(o);
    r->z = r->l = 0;
    if (r->c) { r->w = r->c->w; r->h = r->c->h; r->at = 0; return 0; }
    if (!r->t) return vm_set_error(vm, E_TYPE, "expected a picture, not %s", type_name(o));
    if (arg_int(vm, level, 0, r->t->levels - 1, &l) || arg_int(vm, layer, 0, r->t->lv[l].d - 1, &z)) return 1;
    r->w = r->t->lv[l].w; r->h = r->t->lv[l].h; r->z = z; r->l = l;
    r->at = r->t->lv[l].at + (size_t)z * (size_t)r->w * (size_t)r->h;
    return 0;
}
/* copy(to, layer, level, x, y, from, layer, level, x, y, w, h): clipped to both */
static int g_copy(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    Area d, s;
    int v[6];
    if (area(vm, argv[0], argv[1], argv[2], &d) || area(vm, argv[5], argv[6], argv[7], &s)) return 1;
    const int from[6] = {3, 4, 8, 9, 10, 11};
    for (int i = 0; i < 6; i++) if (arg_int(vm, argv[from[i]], -(1 << 24), 1 << 24, &v[i])) return 1;
    pic_sync(s.c, s.t, 0); pic_sync(d.c, d.t, 1);
    for (int y = 0; y < v[5]; y++) {
        const int dy = v[1] + y, sy = v[3] + y;
        if (dy < 0 || dy >= d.h || sy < 0 || sy >= s.h) continue;
        for (int x = 0; x < v[4]; x++) {
            const int dx = v[0] + x, sx = v[2] + x;
            if (dx < 0 || dx >= d.w || sx < 0 || sx >= s.w) continue;
            const size_t da = d.at + (size_t)dy * (size_t)d.w + (size_t)dx, sa = s.at + (size_t)sy * (size_t)s.w + (size_t)sx;
            float p[4];
            if (s.c && d.c) { d.c->px[da] = s.c->px[sa]; continue; }
            if (s.c) argb_to(s.c->px[sa], p); else tex_get(s.t, sa, p);
            if (d.c) d.c->px[da] = argb_of(p); else tex_put(d.t, da, p);
        }
    }
    return 0;
}
/* pixels(picture, layer, level[, format]): its bytes in that format, or its own */
static int g_pixels(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    Area s;
    if (area(vm, argv[0], argv[1], argv[2], &s)) return 1;
    pic_sync(s.c, s.t, 0);
    int fmt = s.c ? F_RGBA8 : s.t->fmt;
    if (argc > 3 && arg_fmt(vm, argv[3], &fmt)) return 1;
    const size_t n = (size_t)s.w * (size_t)s.h, b = fmt_size[fmt];
    SpValue out = typed_u8_new_nz(vm, n * b);
    uint8_t *p = typed_u8_data(out);
    for (size_t i = 0; i < n; i++) {
        float v[4];
        if (s.c) argb_to(s.c->px[i], v); else tex_get(s.t, s.at + i, v);
        px_bytes(fmt, v, p + i * b);
    }
    *ret = out;
    return 0;
}
/* fill(picture, layer, level, format, bytes) */
static int g_fill(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    Area d;
    int fmt = 0;
    if (area(vm, argv[0], argv[1], argv[2], &d) || arg_fmt(vm, argv[3], &fmt)) return 1;
    pic_sync(d.c, d.t, 1);
    if (typed_is(argv[4]) && typed_kind(argv[4]) == TK_F32 && fmt == F_RGBA32F) {
        const size_t want = (size_t)d.w * (size_t)d.h * 4;
        if ((size_t)typed_len(argv[4]) < want) return vm_set_error(vm, E_VALUE, "pixels hold %lld numbers, %zu needed", (long long)typed_len(argv[4]), want);
        float v[4];
        for (size_t i = 0; i < want; i++) {
            SpValue x = v_nil();
            (void)typed_peek(argv[4], v_int((int64_t)i), &x);
            v[i & 3] = (float)x.as.f;
            if ((i & 3) == 3) { if (d.c) d.c->px[i / 4] = argb_of(v); else tex_put(d.t, d.at + i / 4, v); }
        }
        return 0;
    }
    const uint8_t *p = typed_u8_data(argv[4]);
    if (!p) return vm_set_error(vm, E_TYPE, "pixels must be a typed.u8, not %s", type_name(argv[4]));
    const size_t n = (size_t)d.w * (size_t)d.h, b = fmt_size[fmt];
    if ((size_t)typed_len(argv[4]) < n * b) return vm_set_error(vm, E_VALUE, "pixels hold %lld bytes, %zu needed", (long long)typed_len(argv[4]), n * b);
    for (size_t i = 0; i < n; i++) {
        float v[4];
        px_value(fmt, p + i * b, v);
        if (d.c) d.c->px[i] = argb_of(v); else tex_put(d.t, d.at + i, v);
    }
    return 0;
}
/* blocks(picture, layer, level, format, bytes, at): a compressed picture as large as the level (whole blocks, so more at its edges) */
enum { BL_DXT1, BL_DXT3, BL_DXT5, BL_BC4, BL_BC4S, BL_BC5, BL_BC5S, BL_BC6H, BL_BC6HS, BL_BC7, BL_ETC1, BL_ETC2RGB, BL_ETC2RGBA, BL_ETC2RGBA1, BL_EACR, BL_EACRS, BL_EACRG, BL_EACRGS, BL_ASTC };
#include "blocks.inc"
static int g_blocks(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    static const char *const names[BL_ASTC] = {"DXT1", "DXT3", "DXT5", "BC4", "BC4s", "BC5", "BC5s", "BC6h", "BC6hs", "BC7", "ETC1", "ETC2rgb", "ETC2rgba", "ETC2rgba1", "EACr", "EACrs", "EACrg", "EACrgs"};
    static const uint8_t half[BL_ASTC] = {1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 1, 1, 0, 1, 1, 1, 0, 0};
    (void)argc; (void)ret;
    Area d;
    int f = 0, bw = 4, bh = 4, at = 0;
    if (area(vm, argv[0], argv[1], argv[2], &d)) return 1;
    if (argv[3].type != T_STRING) return vm_set_error(vm, E_TYPE, "format must be a string, not %s", type_name(argv[3]));
    const char *name = AS_STR(argv[3])->dp;
    while (f < BL_ASTC && strcmp(name, names[f]) != 0) f++;
    if (f == BL_ASTC) {      /* ASTC10x8 */
        char *e = NULL;
        if (strncmp(name, "ASTC", 4) == 0) { bw = (int)strtol(name + 4, &e, 10); bh = *e == 'x' ? (int)strtol(e + 1, &e, 10) : 0; }
        if (!e || *e || bw < 4 || bw > 12 || bh < 4 || bh > 12) return vm_set_error(vm, E_VALUE, "no blocks of format %s", name);
    }
    const uint8_t *p = typed_u8_data(argv[4]);
    if (!p) return vm_set_error(vm, E_TYPE, "blocks must be a typed.u8, not %s", type_name(argv[4]));
    if (arg_int(vm, argv[5], 0, INT32_MAX, &at)) return 1;
    const size_t size = f < BL_ASTC && half[f] ? 8 : 16, wide = (size_t)((d.w + bw - 1) / bw), high = (size_t)((d.h + bh - 1) / bh), len = (size_t)typed_len(argv[4]);
    if ((size_t)at > len || len - (size_t)at < wide * high * size) return vm_set_error(vm, E_VALUE, "%zu bytes of blocks are needed, there are %zu", wide * high * size, (size_t)at > len ? 0 : len - (size_t)at);
    p += at;
    pic_sync(d.c, d.t, 1);
    for (size_t y = 0; y < high; y++) for (size_t x = 0; x < wide; x++, p += size) {
        float o[144 * 4];
        if (f <= BL_BC5S) bc_block(f, p, o);
        else if (f <= BL_BC6HS) bc6_block(p, f == BL_BC6HS, o);
        else if (f == BL_BC7) bc7_block(p, o);
        else if (f == BL_ASTC) astc_block(p, bw, bh, o);
        else if (f >= BL_EACR) {
            for (int i = 0; i < 16; i++) { o[4 * i + 1] = o[4 * i + 2] = 0.0f; o[4 * i + 3] = 1.0f; }
            eac_channel(p, f == BL_EACRS || f == BL_EACRGS ? 2 : 1, o);
            if (f >= BL_EACRG) eac_channel(p + 8, f == BL_EACRGS ? 2 : 1, o + 1);
        } else {
            etc_block(f == BL_ETC2RGBA ? p + 8 : p, f == BL_ETC2RGBA1, o);
            if (f == BL_ETC2RGBA) eac_channel(p, 0, o + 3);
        }
        for (int j = 0; j < bh; j++) for (int i = 0; i < bw; i++) {
            const size_t px = x * (size_t)bw + (size_t)i, py = y * (size_t)bh + (size_t)j;
            if (px >= (size_t)d.w || py >= (size_t)d.h) continue;
            const size_t to = d.at + py * (size_t)d.w + px;
            if (d.c) d.c->px[to] = argb_of(o + 4 * (j * bw + i)); else tex_put(d.t, to, o + 4 * (j * bw + i));
        }
    }
    return 0;
}
static int gpu_mipmaps(Tex *t);
/* mipmaps(): every level from the one before, 2 x 2 pixels (2 x 2 x 2 in a volume) to one */
static int tm_mipmaps(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    TEX();
    if (t->store == ST_DEPTH || gpu_mipmaps(t)) return 0;
    for (int l = 1; l < t->levels; l++) {
        const Level *a = &t->lv[l - 1], *b = &t->lv[l];
        for (int z = 0; z < b->d; z++) for (int y = 0; y < b->h; y++) for (int x = 0; x < b->w; x++) {
            float sum[4] = {0};
            int n = 0;
            for (int k = 0; k < (t->dim == 3 && a->d > 1 ? 2 : 1); k++) for (int j = 0; j < (a->h > 1 ? 2 : 1); j++) for (int i = 0; i < (a->w > 1 ? 2 : 1); i++) {
                float v[4];
                const int zz = t->dim == 3 ? 2 * z + k : z;
                tex_get(t, a->at + ((size_t)zz * (size_t)a->h + (size_t)(2 * y + j)) * (size_t)a->w + (size_t)(2 * x + i), v);
                if (t->fmt == F_SRGBA8) for (int c = 0; c < 3; c++) v[c] = from_srgb(v[c]);
                for (int c = 0; c < 4; c++) sum[c] += v[c];
                n++;
            }
            for (int c = 0; c < 4; c++) { sum[c] /= (float)n; if (t->fmt == F_SRGBA8 && c < 3) sum[c] = to_srgb(sum[c]); }
            tex_put(t, b->at + ((size_t)z * (size_t)b->h + (size_t)y) * (size_t)b->w + (size_t)x, sum);
        }
    }
    return 0;
}
static const NativeDesc tex_methods[] = {
    {"size", 1, 2, tm_size}, {"width", 1, 1, tm_width}, {"height", 1, 1, tm_height}, {"levels", 1, 1, tm_levels}, {"format", 1, 1, tm_format}, {"set_sampler", 9, 9, tm_set_sampler}, {"get", 3, 3, tm_get},
    {"set", 7, 7, tm_set}, {"mipmaps", 1, 1, tm_mipmaps}, {NULL, 0, 0, NULL}};
static void tex_release(void *self) { Tex *t = self; if (t->gpu) gpu_drop(t->gpu); t->gpu = NULL; }
static const NativeClass tex_class = {"texture", tex_methods, tex_release, NULL};

/* ---- reading textures ---- */
enum { CMP_NONE, CMP_LESS, CMP_LEQUAL, CMP_EQUAL, CMP_GEQUAL, CMP_GREATER, CMP_NOTEQUAL, CMP_ALWAYS, CMP_NEVER };
static int compare(int op, float a, float b) {
    switch (op) {
        case CMP_LESS: return a < b; case CMP_LEQUAL: return a <= b; case CMP_EQUAL: return a == b; case CMP_GEQUAL: return a >= b;
        case CMP_GREATER: return a > b; case CMP_NOTEQUAL: return a != b; case CMP_NEVER: return 0; default: return 1;
    }
}
typedef struct Samp { const uint32_t *px; const float *f, *z; const Level *lv; int dim, levels, srgb; Sampler s; Level one; } Samp;
typedef struct Bind { const Samp *s; float ysign; long fuel; } Bind;
static const uint32_t white_px = 0xFFFFFFFFu;

static void samp_of(SpValue v, Samp *s) {
    const Canvas *c = canvas_raw(v);
    const Tex *t = tex_peek(v);
    memset(s, 0, sizeof *s);
    s->levels = 1;
    if (t) { s->px = t->store == ST_ARGB ? t->u.px : NULL; s->f = t->store == ST_FLOAT ? t->u.f : NULL; s->z = t->store == ST_DEPTH ? t->z : NULL; s->lv = t->lv; s->dim = t->dim; s->levels = t->levels; s->srgb = t->fmt == F_SRGBA8; s->s = t->samp; return; }
    s->one = (Level){c ? c->w : 1, c ? c->h : 1, 1, 0};
    s->px = c ? c->px : &white_px;
    s->lv = &s->one;
    if (c) s->s = c->samp;
}
static int wrap(int i, int n, int mode) {      /* -1: outside, zero */
    if ((unsigned)i < (unsigned)n) return i;
    if (mode == 0) return i < 0 ? 0 : n - 1;
    if (mode == 3) return -1;
    if (mode == 1) { i %= n; return i < 0 ? i + n : i; }
    i %= 2 * n;
    if (i < 0) i += 2 * n;
    return i < n ? i : 2 * n - 1 - i;
}
static void texel(const Samp *s, const Level *l, int x, int y, int z, float *v) {
    x = wrap(x, l->w, s->s.wrap[0]);
    y = wrap(y, l->h, s->s.wrap[1]);
    if (s->dim == 3) z = wrap(z, l->d, s->s.wrap[2]);
    if ((x | y | z) < 0) { v[0] = v[1] = v[2] = v[3] = 0.0f; return; }
    const size_t at = l->at + ((size_t)z * (size_t)l->h + (size_t)y) * (size_t)l->w + (size_t)x;
    if (s->px) {
        const uint32_t p = s->px[at];
        if (s->srgb) { v[0] = srgb_table[p >> 16 & 255]; v[1] = srgb_table[p >> 8 & 255]; v[2] = srgb_table[p & 255]; v[3] = (float)(p >> 24) * (1.0f / 255.0f); }
        else { v[0] = (float)(p >> 16 & 255) * (1.0f / 255.0f); v[1] = (float)(p >> 8 & 255) * (1.0f / 255.0f); v[2] = (float)(p & 255) * (1.0f / 255.0f); v[3] = (float)(p >> 24) * (1.0f / 255.0f); }
    } else if (s->f) memcpy(v, &s->f[at * 4], 4 * sizeof *v);
    else { v[0] = s->z[at]; v[1] = v[2] = 0.0f; v[3] = 1.0f; }
}
static int ifloor(float v) { if (!(v > -1e9f)) return -1000000000; if (v > 1e9f) return 1000000000; const int i = (int)v; return i - ((float)i > v); }
static int cube_face(float x, float y, float z, float *u, float *v) {
    const float ax = fabsf(x), ay = fabsf(y), az = fabsf(z);
    float m, s, t;
    int f;
    if (ax >= ay && ax >= az) { f = x < 0.0f; m = ax; s = f ? z : -z; t = -y; }
    else if (ay >= az) { f = 2 + (y < 0.0f); m = ay; s = x; t = f == 3 ? -z : z; }
    else { f = 4 + (z < 0.0f); m = az; s = f == 5 ? -x : x; t = -y; }
    if (m == 0.0f) m = 1.0f;
    *u = 0.5f * (s / m + 1.0f); *v = 0.5f * (t / m + 1.0f);
    return f;
}
/* a texel of a cube's face, or of the face beside it for one that lies outside */
static int cube_texel(const Samp *s, const Level *l, int f, int x, int y, float *v) {
    const int n = l->w, ox = x < 0 || x >= n, oy = y < 0 || y >= n;
    if (ox && oy) return 0;      /* there is none at a corner */
    if (ox || oy) {
        const float a = ((float)x + 0.5f) / (float)n * 2.0f - 1.0f, b = ((float)y + 0.5f) / (float)n * 2.0f - 1.0f;
        float d[3], p, q;
        switch (f) {
            case 0: d[0] = 1; d[1] = -b; d[2] = -a; break; case 1: d[0] = -1; d[1] = -b; d[2] = a; break;
            case 2: d[0] = a; d[1] = 1; d[2] = b; break; case 3: d[0] = a; d[1] = -1; d[2] = -b; break;
            case 4: d[0] = a; d[1] = -b; d[2] = 1; break; default: d[0] = -a; d[1] = -b; d[2] = -1; break;
        }
        f = cube_face(d[0], d[1], d[2], &p, &q);
        x = ifloor(p * (float)n); y = ifloor(q * (float)n);
        x = x < 0 ? 0 : x >= n ? n - 1 : x; y = y < 0 ? 0 : y >= n ? n - 1 : y;
    }
    texel(s, l, x, y, f, v);
    return 1;
}
/* one level: u, v, w in 0..1 (z: the layer or face already chosen) */
static void sample_level(const Samp *s, int level, int nearest, float u, float v, float w, int z, float ref, int shadow, float *out) {
    const Level *l = &s->lv[level];
    const float x = u * (float)l->w, y = v * (float)l->h, zz = w * (float)l->d;
    if (nearest) {
        texel(s, l, ifloor(x), ifloor(y), s->dim == 3 ? ifloor(zz) : z, out);
        if (shadow) out[0] = compare(s->s.cmp, out[0], ref) ? 1.0f : 0.0f;
        return;
    }
    const int x0 = ifloor(x - 0.5f), y0 = ifloor(y - 0.5f), z0 = s->dim == 3 ? ifloor(zz - 0.5f) : z;
    const float fx = x - 0.5f - (float)x0, fy = y - 0.5f - (float)y0, fz = s->dim == 3 ? zz - 0.5f - (float)z0 : 0.0f;
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    if (s->dim == 2 && (x0 < 0 || y0 < 0 || x0 + 1 >= l->w || y0 + 1 >= l->h)) {      /* across the edges of a cube */
        float t[4][4], mean[4] = {0};
        int none = -1;
        for (int i = 0; i < 4; i++) {
            if (!cube_texel(s, l, z, x0 + (i & 1), y0 + (i >> 1), t[i])) { none = i; continue; }
            if (shadow) t[i][0] = compare(s->s.cmp, t[i][0], ref) ? 1.0f : 0.0f;
            for (int c = 0; c < 4; c++) mean[c] += t[i][c] * (1.0f / 3.0f);
        }
        if (none >= 0) memcpy(t[none], mean, sizeof mean);
        for (int i = 0; i < 4; i++) for (int c = 0; c < 4; c++) out[c] += (i & 1 ? fx : 1.0f - fx) * (i >> 1 ? fy : 1.0f - fy) * t[i][c];
        return;
    }
    for (int k = 0; k < (s->dim == 3 ? 2 : 1); k++) for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) {
        const float weight = (i ? fx : 1.0f - fx) * (j ? fy : 1.0f - fy) * (k ? fz : 1.0f - fz);
        float t[4];
        texel(s, l, x0 + i, y0 + j, z0 + k, t);
        if (shadow) t[0] = compare(s->s.cmp, t[0], ref) ? 1.0f : 0.0f;
        for (int c = 0; c < 4; c++) out[c] += weight * t[c];
    }
}
static void sample_lod(const Samp *s, float lod, const float *c, float ref, int shadow, float *out) {
    float u = c[0], v = c[1], w = c[2];
    int z = 0;
    if (s->dim == 1) { z = ifloor(w + 0.5f); z = z < 0 ? 0 : z >= s->lv[0].d ? s->lv[0].d - 1 : z; }
    else if (s->dim == 2) z = cube_face(c[0], c[1], c[2], &u, &v);
    lod += s->s.bias;
    const int small = lod > 0.0f, near = small ? s->s.min : s->s.mag;
    if (!small || s->s.mip == 0 || s->levels == 1) { sample_level(s, 0, near, u, v, w, z, ref, shadow, out); return; }
    const float top = (float)(s->levels - 1);
    if (lod > top) lod = top;
    if (s->s.mip == 1) { sample_level(s, (int)(lod + 0.5f), near, u, v, w, z, ref, shadow, out); return; }
    const int l = (int)lod;
    const float f = lod - (float)l;
    sample_level(s, l, near, u, v, w, z, ref, shadow, out);
    if (f > 0.0f && l + 1 < s->levels) {
        float b[4];
        sample_level(s, l + 1, near, u, v, w, z, ref, shadow, b);
        for (int k = 0; k < 4; k++) out[k] += (b[k] - out[k]) * f;
    }
}
/* the common case, all lanes at once: an 8-bit picture without mipmaps, straight on */
FAST_FN static void sample_plain(const Samp *s, const Cell *U, const Cell *V, int nearest, Cell (*out)[LANES]) {
    const int w = s->one.w, h = s->one.h, clamp = s->s.wrap[0] == 0 && s->s.wrap[1] == 0;
    const uint32_t *px = s->px;
    const float fw = (float)w, fh = (float)h;
    int xi[LANES], yi[LANES];
    float fx[LANES], fy[LANES];
    const float shift = nearest ? 0.0f : 0.5f;
    LOOP_HINT for (int i = 0; i < LANES; i++) {
        float x = U[i].f * fw - shift, y = V[i].f * fh - shift;
        x = x > -1e9f ? x : -1e9f; x = x < 1e9f ? x : 1e9f;
        y = y > -1e9f ? y : -1e9f; y = y < 1e9f ? y : 1e9f;
        const int a = (int)x, b = (int)y;
        const int xx = a - ((float)a > x), yy = b - ((float)b > y);
        xi[i] = xx; yi[i] = yy; fx[i] = x - (float)xx; fy[i] = y - (float)yy;
    }
    uint32_t t[4][LANES];
    for (int k = 0; k < (nearest ? 1 : 4); k++) for (int i = 0; i < LANES; i++) {
        int x = xi[i] + (k & 1), y = yi[i] + (k >> 1);
        if (clamp) { x = x < 0 ? 0 : x >= w ? w - 1 : x; y = y < 0 ? 0 : y >= h ? h - 1 : y; }
        else { x = wrap(x, w, s->s.wrap[0]); y = wrap(y, h, s->s.wrap[1]); if ((x | y) < 0) { t[k][i] = 0; continue; } }
        t[k][i] = px[(size_t)y * (size_t)w + (size_t)x];
    }
    static const int shifts[4] = {16, 8, 0, 24};
    for (int c = 0; c < 4; c++) {
        const int sh = shifts[c];
        Cell *o = out[c];
        if (nearest) { LOOP_HINT for (int i = 0; i < LANES; i++) o[i].f = (float)(int)(t[0][i] >> sh & 255) * (1.0f / 255.0f); }
        else LOOP_HINT for (int i = 0; i < LANES; i++) {
            const float p = (float)(int)(t[0][i] >> sh & 255), q = (float)(int)(t[1][i] >> sh & 255), r = (float)(int)(t[2][i] >> sh & 255), u = (float)(int)(t[3][i] >> sh & 255);
            const float a = p + (q - p) * fx[i], b = r + (u - r) * fx[i];
            o[i].f = (a + (b - a) * fy[i]) * (1.0f / 255.0f);
        }
    }
}
static void tex_op(const Ins *o, Cell (*r)[LANES], struct Bind *bind) {
    const int flags = o->imm, dim = flags >> TX_DIM & 3, shadow = (flags & TX_SHADOW) != 0;
    const Cell (*C)[LANES] = (const Cell (*)[LANES])&r[o->a];
    const Cell *E = r[o->c];
    const Samp *s = &bind->s[r[o->b][0].i];
    const int nc = dim == 0 ? 2 : 3;
    Cell out[4][LANES];
    if (s->dim != dim) { memset(out, 0, sizeof out); memcpy(r[o->d], out, sizeof out); return; }
    if (flags & TX_FETCH) {
        for (int i = 0; i < LANES; i++) {
            const int l = E[i].i;
            float v[4] = {0};
            if (l >= 0 && l < s->levels) {
                const Level *q = &s->lv[l];
                const int x = C[0][i].i, y = C[1][i].i, z = nc > 2 ? C[2][i].i : 0;
                if (x >= 0 && y >= 0 && z >= 0 && x < q->w && y < q->h && z < q->d) texel(s, q, x, y, z, v);
            }
            for (int k = 0; k < 4; k++) out[k][i].f = v[k];
        }
        memcpy(r[o->d], out, sizeof out);
        return;
    }
    if (dim == 0 && s->px && !s->srgb && !shadow && s->lv == &s->one && s->s.min == s->s.mag) { sample_plain(s, C[0], C[1], s->s.min, out); memcpy(r[o->d], out, sizeof out); return; }
    const int need = s->s.min != s->s.mag || (s->s.mip && s->levels > 1);
    float lod[LANES] = {0};
    if (flags & TX_LOD) for (int i = 0; i < LANES; i++) lod[i] = E[i].f;
    else if (need) {
        const float sz[3] = {(float)s->lv[0].w, (float)s->lv[0].h, dim == 3 ? (float)s->lv[0].d : 0.0f};
        const Cell (*G)[LANES] = (const Cell (*)[LANES])&r[o->c];
        for (int i = 0; i < LANES; i++) {
            float dx = 0.0f, dy = 0.0f;
            if (dim == 2) {      /* change of the place on the face */
                float a[4][2];
                const int at[4] = {i & ~1, i | 1, i & ~8, i | 8};
                int f[4];
                for (int k = 0; k < 4; k++) f[k] = cube_face(C[0][at[k]].f, C[1][at[k]].f, C[2][at[k]].f, &a[k][0], &a[k][1]);
                for (int k = 0; k < 2; k++) {
                    const float p = f[0] == f[1] ? (a[1][k] - a[0][k]) * sz[0] : 0.0f, q = f[2] == f[3] ? (a[3][k] - a[2][k]) * sz[0] : 0.0f;
                    dx += p * p; dy += q * q;
                }
            } else for (int k = 0; k < (dim == 1 ? 2 : nc); k++) {
                const float p = (flags & TX_GRAD ? (k < 2 ? G[k][i].f : 0.0f) : C[k][i | 1].f - C[k][i & ~1].f) * sz[k];
                const float q = (flags & TX_GRAD ? (k < 2 ? G[2 + k][i].f : 0.0f) : C[k][i | 8].f - C[k][i & ~8].f) * sz[k];
                dx += p * p; dy += q * q;
            }
            const float m = dx > dy ? dx : dy;
            lod[i] = m > 0.0f ? 0.5f * log2f(m) : -100.0f;
            if (flags & TX_BIAS) lod[i] += E[i].f;
        }
    }
    for (int i = 0; i < LANES; i++) {
        const float c[3] = {C[0][i].f, C[1][i].f, nc > 2 ? C[2][i].f : 0.0f};
        float v[4];
        sample_lod(s, lod[i], c, shadow ? C[nc][i].f : 0.0f, shadow, v);
        for (int k = 0; k < 4; k++) out[k][i].f = v[k];
    }
    memcpy(r[o->d], out, sizeof out);
}
static void texsize_op(const Ins *o, Cell (*r)[LANES], struct Bind *bind) {
    const Samp *s = &bind->s[r[o->a][0].i];
    for (int i = 0; i < LANES; i++) {
        int l = r[o->b][i].i;
        l = l < 0 ? 0 : l >= s->levels ? s->levels - 1 : l;
        const Level q = s->lv[l];
        r[o->d][i].i = q.w; r[o->d + 1][i].i = q.h; r[o->d + 2][i].i = q.d;
    }
}

/* ---- arithmetic the compiler can do on many lanes at once ---- */
static inline __attribute__((always_inline)) double f_near(double v) { const double m = 6755399441055744.0; return (v + m) - m; }
static inline __attribute__((always_inline)) float f_floor(float v) { const double d = v, n = f_near(d); return (float)(n - (n > d ? 1.0 : 0.0)); }
static inline __attribute__((always_inline)) float f_sin(double t) {      /* sin(pi t) */
    const double n = f_near(t), x = (t - n) * 3.14159265358979323846, x2 = x * x, half = n * 0.5, sg = 1.0 - 4.0 * fabs(half - f_near(half));
    return (float)(sg * x * (1.0 + x2 * (-1.6666666666666666e-1 + x2 * (8.3333333333333333e-3 + x2 * (-1.984126984126984e-4 + x2 * (2.7557319223985893e-6 + x2 * -2.505210838544172e-8))))));
}
static inline __attribute__((always_inline)) double f_log2(float v) {      /* below 0: not a number; 0: about minus infinity */
    Cell c, m;
    c.f = v;
    const int32_t e = (c.i - 0x3f3504f3) >> 23;
    m.i = c.i - (int32_t)((uint32_t)e << 23);
    const double x = (double)m.f, s = (x - 1.0) / (x + 1.0), q = s * s;
    const double r = (double)e + s * (2.8853900817779268 + q * (0.9617966939259756 + q * (0.5770780163555854 + q * (0.41219858311113240 + q * (0.3205988979753252 + q * 0.26230818925253880)))));
    const double z = v == 0.0f ? -1e30 : r;
    return v < 0.0f || v != v ? (double)NAN : v > 3.4028234e38f ? 1e30 : z;
}
static inline __attribute__((always_inline)) float f_exp2(double v) {
    const double t = v < 128.5 ? v : 128.5, w = t > -127.0 ? t : -127.0, n = f_near(w), f = (w - n) * 0.69314718055994530942;
    const double p = 1.0 + f * (1.0 + f * (0.5 + f * (1.6666666666666666e-1 + f * (4.1666666666666664e-2 + f * (8.3333333333333332e-3 + f * (1.3888888888888889e-3 + f * 1.9841269841269841e-4))))));
    Cell a, b;
    const int32_t k = (int32_t)n, h = k >> 1;
    a.i = (h + 127) << 23; b.i = (k - h + 127) << 23;
    const float r = (float)(p * (double)a.f * (double)b.f);
    return v != v ? NAN : v < -126.0 ? 0.0f : r;
}
#define RUN run_base
#define RUN_ATTR FAST_FN
#include "gl_run.inc"
#if defined(__x86_64__) && defined(__GNUC__) && !defined(__clang__) && !defined(_WIN32)
#define HAVE_WIDE 1
#define RUN run_wide
#define RUN_ATTR __attribute__((optimize("O3", "no-math-errno", "no-trapping-math"), target("avx2")))
#include "gl_run.inc"
#endif
static void run_code(const Ins *o, Cell (*r)[LANES], Bind *b) {
#ifdef HAVE_WIDE
    static int wide = -1;
    if (wide < 0) wide = __builtin_cpu_supports("avx2") != 0;
    if (wide) { run_wide(o, r, b, 0); return; }
#endif
    run_base(o, r, b, 0);
}
static void run_pure(const Ins *o, Cell (*r)[LANES]) { run_base(o, r, NULL, 1); }

/* ---------------------------------------------------------------- */
/* shaders                                                           */
/* ---------------------------------------------------------------- */
typedef struct Stage {
    Ins *pre, *main;
    int nreg, nperm, nuni, nin, nout, nslots;
    Uni *uni;
    GLink *in, *out;
    char *names;
    Cell *val;          /* constants and uniforms: nperm of them */
    uint8_t *kind;
    void *mem;
    Cell (*r)[LANES];
    int dirty, disc, fragout[8], pos, psize, fragcoord, facing, vid, iid, pointcoord, fragdepth, discards, writes_depth, multi;
    int u_model, u_proj, u_mvp, u_normal, u_screen;
    char *src;          /* for the compiler of a graphics card */
    int custom, sent;   /* void effect(); does its program know the uniforms? */
} Stage;
struct GProg;
typedef struct Shader { Stage *vs, *ps; SpValue tex[2][64]; int map[64]; struct GProg *prog; } Shader;
static void prog_free(struct GProg *p);
static int gpu_shader(Shader *s, const char **err);
static void gpu_settle(void);

static void stage_free(Stage *s) {
    if (!s) return;
    free(s->pre); free(s->main); free(s->uni); free(s->in); free(s->out); free(s->names); free(s->val); free(s->kind); free(s->mem); free(s->src);
    free(s);
}
static void *dup_mem(const void *p, size_t n) { void *q = malloc(n + 1); if (q && n) memcpy(q, p, n); return q; }
static int uni_find(const Stage *s, const char *name) {
    for (int i = 0; s && i < s->nuni; i++) if (strcmp(s->uni[i].name, name) == 0) return i;
    return -1;
}
static int uni_reg(const Stage *s, const char *name) { const int i = uni_find(s, name); return i < 0 ? -1 : s->uni[i].reg; }
static Stage *stage_new(const char *src, size_t n, int pixel, char *err, size_t errlen) {
    Cx *x = calloc(1, sizeof *x);
    Stage *s = calloc(1, sizeof *s);
    if (!x || !s) { free(x); free(s); (void)snprintf(err, errlen, "out of memory"); return NULL; }
    if (compile(x, src, n, pixel)) {
        (void)snprintf(err, errlen, "%s", x->err);
        cx_free(x); free(x); free(s);
        return NULL;
    }
    size_t len = 1;
    for (int i = 0; i < x->nuni; i++) len += strlen(x->uni[i].name) + 1;
    for (int i = 0; i < x->nin; i++) len += strlen(x->in[i].name) + 1;
    for (int i = 0; i < x->nout; i++) len += strlen(x->out[i].name) + 1;
    s->pre = x->pre.o; s->main = x->main.o;
    x->pre.o = x->main.o = NULL;
    s->nperm = x->nperm; s->nreg = x->nperm + x->maxtemp; s->nuni = x->nuni; s->nin = x->nin; s->nout = x->nout; s->nslots = x->nslots;
    s->uni = dup_mem(x->uni, (size_t)x->nuni * sizeof *x->uni);
    s->in = dup_mem(x->in, (size_t)x->nin * sizeof *x->in);
    s->out = dup_mem(x->out, (size_t)x->nout * sizeof *x->out);
    s->val = dup_mem(x->cval, (size_t)x->nperm * sizeof *x->cval);
    s->kind = dup_mem(x->kind, (size_t)x->nperm);
    s->names = malloc(len);
    s->src = dup_mem(src, n); s->custom = x->custom;
    s->mem = calloc(1, (size_t)s->nreg * sizeof *s->r + 64);
    if (s->src) s->src[n] = 0;
    if (!s->src || !s->uni || !s->in || !s->out || !s->val || !s->kind || !s->names || !s->mem) {
        (void)snprintf(err, errlen, "out of memory");
        cx_free(x); free(x); stage_free(s);
        return NULL;
    }
    char *p = s->names;
#define KEEP(q) do { const size_t k = strlen(q) + 1; memcpy(p, q, k); (q) = p; p += k; } while (0)
    for (int i = 0; i < s->nuni; i++) KEEP(s->uni[i].name);
    for (int i = 0; i < s->nin; i++) KEEP(s->in[i].name);
    for (int i = 0; i < s->nout; i++) KEEP(s->out[i].name);
#undef KEEP
    s->r = (Cell (*)[LANES])(((uintptr_t)s->mem + 63) & ~(uintptr_t)63);
    for (int i = 0; i < s->nperm; i++) if (s->kind[i]) for (int k = 0; k < LANES; k++) s->r[i][k] = s->val[i];
    s->dirty = 1;
    s->disc = x->disc; memcpy(s->fragout, x->fragout, sizeof s->fragout);
    s->pos = x->pos; s->psize = x->psize; s->fragcoord = x->fragcoord; s->facing = x->facing; s->vid = x->vid; s->iid = x->iid; s->pointcoord = x->pointcoord; s->fragdepth = x->fragdepth;
    s->discards = x->discs != 0; s->writes_depth = x->writes_depth;
    s->multi = 0;
    for (size_t i = 0; i + 13 <= n && !s->multi; i++) s->multi = memcmp(src + i, "love_Canvases", 13) == 0 || memcmp(src + i, "gl_FragData", 11) == 0;
    s->u_model = uni_reg(s, "ViewSpaceFromLocal"); s->u_proj = uni_reg(s, "ClipSpaceFromView"); s->u_mvp = uni_reg(s, "ClipSpaceFromLocal"); s->u_normal = uni_reg(s, "ViewNormalFromLocal"); s->u_screen = uni_reg(s, "love_ScreenSize");
    cx_free(x);
    free(x);
    return s;
}
static void uni_set(Stage *s, int reg, const Cell *v, int n) {
    if (reg < 0 || memcmp(&s->val[reg], v, (size_t)n * sizeof *v) == 0) return;
    s->sent = 0;
    for (int i = 0; i < n; i++) { s->val[reg + i] = v[i]; for (int k = 0; k < LANES; k++) s->r[reg + i][k] = v[i]; }
    s->dirty = 1;
}
static void sh_release(void *self) { Shader *s = self; stage_free(s->vs); stage_free(s->ps); s->vs = s->ps = NULL; prog_free(s->prog); s->prog = NULL; }
static void sh_trace(VM *vm, SNativeObj *o) {
    const Shader *s = o->data;
    for (int k = 0; k < 2; k++) { const Stage *g = k ? s->ps : s->vs; for (int i = 0; g && i < g->nslots; i++) gc_mark(vm, s->tex[k][i]); }
}
static const NativeClass sh_class;
static Shader *sh_peek(SpValue v) { return v.type == T_NATIVE && AS_NATIVE(v)->cls == &sh_class ? (Shader *)AS_NATIVE(v)->data : NULL; }
#define SHADER() Shader *s = sh_peek(argv[0]); (void)argc; (void)ret; if (!s) return vm_set_error(vm, E_TYPE, "expected a shader, not %s", type_name(argv[0]))

/* shader(vertex code or nil, pixel code or nil) */
static int g_shader(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    char err[600] = "";
    Stage *g[2] = {NULL, NULL};
    for (int i = 0; i < 2; i++) if (argv[i].type == T_STRING) {
        g[i] = stage_new(AS_STR(argv[i])->dp, AS_STR(argv[i])->len, i, err, sizeof err);
        if (!g[i]) { if (i) stage_free(g[0]); return vm_set_error(vm, E_VALUE, "Error validating %s shader code:\n%s\nERROR: 1 compilation errors.  No code generated.", i ? "pixel" : "vertex", err); }
    }
    int map[64] = {0};
    for (int i = 0, k = 0; g[1] && i < g[1]->nin; i++) {      /* where the pixel stage's inputs come from */
        const GLink *in = &g[1]->in[i];
        int from = -1, off = 4;
        if (g[0]) { for (int j = 0; j < g[0]->nout; j++) { if (strcmp(g[0]->out[j].name, in->name) == 0 && g[0]->out[j].size == in->size) from = off; off += g[0]->out[j].size; } }
        else from = strcmp(in->name, "VaryingTexCoord") == 0 ? 4 : strcmp(in->name, "VaryingColor") == 0 ? 8 : -1;
        if (k + in->size > 64) { stage_free(g[0]); stage_free(g[1]); return vm_set_error(vm, E_VALUE, "Cannot link shader program object:\nerror: Too many fragment shader varyings"); }
        for (int j = 0; j < in->size; j++) map[k++] = from < 0 ? -1 : from + j;      /* not written: 0 */
    }
    SNativeObj *o = vm_new_native_obj(vm, &sh_class, sizeof(Shader));
    Shader *s = o->data;
    s->vs = g[0]; s->ps = g[1];
    memcpy(s->map, map, sizeof map);
    for (int k = 0; k < 2; k++) for (int i = 0; i < 64; i++) s->tex[k][i] = v_nil();
    const char *why = NULL;
    if (gpu_shader(s, &why)) return vm_set_error(vm, E_VALUE, "%s", why);
    *ret = v_obj(T_NATIVE, o);
    return 0;
}
/* uniform(name): nil, or [kind, rows, columns, count, texture kind, is a shadow sampler]; kind: 1 float, 2 int, 3 uint, 4 bool, 5 sampler */
static int sm_uniform(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SHADER();
    if (argv[1].type != T_STRING) return vm_set_error(vm, E_TYPE, "name must be a string, not %s", type_name(argv[1]));
    for (int k = 0; k < 2; k++) {
        const Stage *g = k ? s->ps : s->vs;
        const int i = uni_find(g, AS_STR(argv[1])->dp);
        if (i >= 0 && g->uni[i].used) { const Uni *u = &g->uni[i]; return ints_out(vm, ret, (int[]){(int)u->b, u->rows, u->cols, u->count, u->dim, u->shadow}, 6); }
    }
    return 0;
}
/* send(name, numbers): as they lie in memory (matrices by columns); fewer than the uniform holds leave the rest */
static int sm_send(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SHADER();
    if (argv[1].type != T_STRING || argv[2].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "send(name, array)");
    gpu_settle();
    const SArray *a = AS_ARRAY(argv[2]);
    for (int k = 0; k < 2; k++) {
        Stage *g = k ? s->ps : s->vs;
        const int i = uni_find(g, AS_STR(argv[1])->dp);
        if (i < 0) continue;
        const Uni *u = &g->uni[i];
        const int size = u->rows * u->cols * u->count;
        for (int j = 0; j < size && j < a->len; j++) {
            double d = 0.0;
            Cell c;
            if (arg_num(vm, array_get(a, j), &d)) return 1;
            if (u->b == TB_FLOAT) c.f = (float)d;
            else if (u->b == TB_BOOL) c.i = d != 0.0 ? -1 : 0;
            else if (u->b == TB_UINT) c.u = d >= 0.0 && d < 4294967296.0 ? (uint32_t)d : (uint32_t)(int32_t)(d > -2147483649.0 && d < 0.0 ? d : 0.0);
            else c.i = d > -2147483649.0 && d < 2147483648.0 ? (int32_t)d : 0;
            uni_set(g, u->reg + j, &c, 1);
        }
    }
    return 0;
}
/* texture(name, index, picture) */
static int sm_texture(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SHADER();
    int at = 0;
    if (argv[1].type != T_STRING) return vm_set_error(vm, E_TYPE, "name must be a string, not %s", type_name(argv[1]));
    if (arg_int(vm, argv[2], 0, 63, &at)) return 1;
    if (argv[3].type != T_NIL && !canvas_raw(argv[3]) && !tex_peek(argv[3])) return vm_set_error(vm, E_TYPE, "expected a picture, not %s", type_name(argv[3]));
    gpu_settle();
    for (int k = 0; k < 2; k++) {
        const Stage *g = k ? s->ps : s->vs;
        const int i = uni_find(g, AS_STR(argv[1])->dp);
        if (i < 0 || g->uni[i].b != TB_SAMPLER || at >= g->uni[i].count) continue;
        s->tex[k][g->uni[i].slot + at] = argv[3];
        gc_wb(vm, &AS_NATIVE(argv[0])->h, argv[3]);
    }
    return 0;
}
/* attribute(name): does the vertex stage have it? */
static int sm_attribute(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SHADER();
    *ret = v_bool(0);
    for (int i = 0; s->vs && argv[1].type == T_STRING && i < s->vs->nin; i++) if (strcmp(s->vs->in[i].name, AS_STR(argv[1])->dp) == 0) *ret = v_bool(1);
    return 0;
}
static const NativeDesc sh_methods[] = {{"uniform", 2, 2, sm_uniform}, {"send", 3, 3, sm_send}, {"texture", 4, 4, sm_texture}, {"attribute", 2, 2, sm_attribute}, {NULL, 0, 0, NULL}};
static const NativeClass sh_class = {"shader", sh_methods, sh_release, sh_trace};

typedef struct GBuf GBuf;
static GBuf *buf_peek(SpValue v);
static int g_buffer(VM *vm, int argc, SpValue *argv, SpValue *ret);
static int g_indices(VM *vm, int argc, SpValue *argv, SpValue *ret);
#include "gl_draw.inc"

/* opaque(canvas): no pixel of it lets anything through */
static int g_opaque(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    Canvas *c = canvas_peek(argv[0]);
    if (!c) return vm_set_error(vm, E_TYPE, "expected a canvas, not %s", type_name(argv[0]));
    for (size_t i = 0; i < (size_t)c->w * (size_t)c->h; i++) c->px[i] |= 0xFF000000u;
    return 0;
}
/* gpu(): [version, maker, card] of the OpenGL that draws, or nil */
static int g_gpu(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)argv;
    if (!G.on) return 0;
    SArray *a = vm_new_array(vm, 3);
    *ret = v_obj(T_ARRAY, a);
    for (int i = 0; i < 3; i++) if (array_push(vm, a, v_obj(T_STRING, vm_new_string(vm, G.info[i], strlen(G.info[i]))))) return 1;
    const char *force = getenv("SPRINT_GPU");      /* 1: even if the processor does the work of the graphics card */
    return force && force[0] == '1' ? array_push(vm, a, v_bool(1)) : 0;
}
/* samples(picture, n): what is drawn on it has n samples a pixel, as far as the graphics card can; gives how many (0: one) */
static int g_samples(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int n = 0;
    Canvas *c = canvas_raw(argv[0]);
    Tex *t = tex_peek(argv[0]);
    if ((!c && !t) || arg_int(vm, argv[1], 0, 64, &n)) return c || t ? 1 : vm_set_error(vm, E_TYPE, "expected a picture, not %s", type_name(argv[0]));
    *ret = v_int(0);
    if (!G.on || (t && (t->dim != 0 || t->levels > 1))) return 0;
    GTex *g = gt_of(c, t);
    if (!g) return no_memory(vm);
    gpu_samples(g, n);
    *ret = v_int(g->samples);
    return 0;
}

/* png_rows(bytes, bytes a row, 16-bit?): each row with the filter byte 0 in front, 16-bit numbers with the high byte first */
static int g_png_rows(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int row = 0;
    const uint8_t *p = typed_u8_data(argv[0]);
    if (!p || arg_int(vm, argv[1], 1, 1 << 24, &row)) return p ? 1 : vm_set_error(vm, E_TYPE, "png_rows takes a typed.u8");
    const size_t h = (size_t)typed_len(argv[0]) / (size_t)row, deep = sp_truthy(argv[2]) ? 1 : 0;
    SpValue out = typed_u8_new_nz(vm, h * ((size_t)row + 1));
    uint8_t *q = typed_u8_data(out);
    for (size_t y = 0; y < h; y++, p += row) { *q++ = 0; for (size_t i = 0; i < (size_t)row; i++) *q++ = p[i ^ deep]; }
    *ret = out;
    return 0;
}
static int g_is_tex(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)vm; (void)argc;
    *ret = v_bool(argv[0].type == T_NATIVE && AS_NATIVE(argv[0])->cls == &tex_class);
    return 0;
}
/* unpack(bytes, [scale, ...]): the numbers of vertices; the scale tells the type: 0 = float, 255 = byte, 65535 = 16 bits */
static int g_unpack(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    const uint8_t *p = typed_u8_data(argv[0]);
    if (!p || argv[1].type != T_ARRAY || AS_ARRAY(argv[1])->len < 1 || AS_ARRAY(argv[1])->len > 256) return vm_set_error(vm, E_TYPE, "unpack takes a typed.u8 and an array");
    const SArray *k = AS_ARRAY(argv[1]);
    double sc[256];
    size_t size = 0;
    for (int64_t i = 0; i < k->len; i++) { if (arg_num(vm, array_get(k, i), &sc[i])) return 1; size += sc[i] == 0.0 ? 4 : sc[i] < 256.0 ? 1 : 2; }
    const size_t n = (size_t)typed_len(argv[0]) / size;
    SArray *a = vm_new_array(vm, n * (size_t)k->len);
    *ret = v_obj(T_ARRAY, a);
    for (size_t v = 0; v < n; v++) for (int64_t i = 0; i < k->len; i++) {
        const int b = sc[i] == 0.0 ? 4 : sc[i] < 256.0 ? 1 : 2;
        Cell c;
        c.u = (uint32_t)get_le(p, b);
        p += b;
        if (array_push(vm, a, v_float(b == 4 ? (double)c.f : (double)c.u / sc[i]))) return 1;
    }
    return 0;
}
/* join([typed.u8, string, ...]): one typed.u8 */
static int g_join(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "join takes an array");
    const SArray *a = AS_ARRAY(argv[0]);
    size_t n = 0;
    for (int64_t i = 0; i < a->len; i++) { const SpValue v = array_get(a, i); if (v.type == T_STRING) n += AS_STR(v)->len; else if (typed_u8_data(v)) n += (size_t)typed_len(v); else return vm_set_error(vm, E_TYPE, "join takes strings and typed.u8"); }
    SpValue out = typed_u8_new_nz(vm, n);
    uint8_t *q = typed_u8_data(out);
    for (int64_t i = 0; i < a->len; i++) {
        const SpValue v = array_get(a, i);
        const size_t k = v.type == T_STRING ? AS_STR(v)->len : (size_t)typed_len(v);
        if (k) memcpy(q, v.type == T_STRING ? (const void *)AS_STR(v)->dp : typed_u8_data(v), k);
        q += k;
    }
    *ret = out;
    return 0;
}

const NativeDesc lib_gl_fns[] = {
    {"png_rows", 3, 3, g_png_rows}, {"join", 1, 1, g_join}, {"unpack", 2, 2, g_unpack}, {"is_tex", 1, 1, g_is_tex},
    {"tex", 6, 6, g_tex}, {"copy", 12, 12, g_copy}, {"pixels", 3, 4, g_pixels}, {"fill", 5, 5, g_fill}, {"blocks", 6, 6, g_blocks}, {"shader", 2, 2, g_shader}, {"buffer", 1, 1, g_buffer}, {"indices", 1, 1, g_indices}, {"gpu", 0, 0, g_gpu}, {"opaque", 1, 1, g_opaque}, {"samples", 2, 2, g_samples}, {"renderer", 0, 0, g_renderer}, {NULL, 0, 0, NULL}};
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
