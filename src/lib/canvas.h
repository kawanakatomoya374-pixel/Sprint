/* What lib_gfx.c and lib_gl.c share: a canvas (a picture of 8-bit pixels with straight alpha) and how a texture is read. */
#ifndef SP_CANVAS_H
#define SP_CANVAS_H
#include "../sp.h"

/* min, mag: 0 linear, 1 nearest; mip: 0 none, 1 nearest, 2 linear; wrap: 0 clamp, 1 repeat, 2 mirrored repeat, 3 clamp to zero;
 * cmp: 0 none, else a comparison (see CMP_ in lib_gl.c) that a depth texture is read through */
typedef struct Sampler { uint8_t min, mag, mip, wrap[3], cmp; float bias; } Sampler;

typedef struct Canvas {
    int w, h;
    int alpha; /* 0..255, applies to every drawing call */
    int cx0, cy0, cx1, cy1; /* clip box [cx0,cx1) x [cy0,cy1), initially the whole canvas */
    /* state of the calls in gfx2d.inc */
    int blend, join, smooth, linear;
    uint32_t col;       /* 0xAARRGGBB */
    double lw, m[6];    /* line width; x' = m0 x + m2 y + m4, y' = m1 x + m3 y + m5 */
    Sampler samp;
    uint32_t px[];
} Canvas;

/* blend modes: the source colour is multiplied by its alpha first, except in those with _PM */
enum { BL_ALPHA, BL_ALPHA_PM, BL_ADD, BL_ADD_PM, BL_SUB, BL_SUB_PM, BL_MUL, BL_REPLACE, BL_REPLACE_PM, BL_SCREEN, BL_LIGHTEN, BL_DARKEN, BL_SCREEN_AM, BL_COUNT };
extern const char *const blend_names[BL_COUNT];

Canvas *canvas_peek(SpValue v); /* NULL when it is not a canvas */
int sampler_args(VM *vm, SpValue *argv, Sampler *out); /* min, mag, mip, wrap x, y, z, cmp, bias */
#endif
