/* _ttf: glyph pictures of TrueType and OpenType fonts (ttf.inc) for the love module.
 *   open(bytes[, index]) -> a face, or an error text
 *   face.index(code point) -> glyph number, 0 when the font has none;  face.count();  face.sized(pixels, hinting) -> a size (0 normal, 1 light, 2 mono, 3 none)
 *   size.metrics() -> [advance, ascent, descent, height] in pixels
 *   size.glyph(glyph number) -> [width, height, left, top, advance, coverage as typed.u8 or nil], or nil for a damaged glyph
 *   size.kern(glyph, glyph) -> pixels
 *   blank(canvas): all of it white and transparent;  stamp(canvas, x, y, width, coverage): white pixels as opaque as the coverage says */
#include "canvas.h"
#include <math.h>
#include "ttf.inc"

typedef struct { Font f; uint8_t *bytes; } Face;
typedef struct { Sized s; SpValue face; } Size;
static void face_release(void *self) { Face *f = self; free(f->bytes); f->bytes = NULL; }
static void size_release(void *self) { Size *z = self; sized_free(&z->s); }
static void size_trace(VM *vm, SNativeObj *o) { gc_mark(vm, ((const Size *)o->data)->face); }
static int out_of_memory(VM *vm) { return vm_set_error(vm, E_MEMORY, "out of memory"); }

static int z_metrics(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    const Size *z = (const Size *)AS_NATIVE(argv[0])->data;
    const Font *f = z->s.f;
    const int32_t v[4] = {(px26(f, &z->s, f->maxadv) + 32) >> 6, (px26(f, &z->s, f->asc) + 63) >> 6, px26(f, &z->s, f->desc) >> 6, (px26(f, &z->s, f->asc - f->desc + f->gap) + 32) >> 6};
    SArray *a = vm_new_array(vm, 4);
    if (!a) return out_of_memory(vm);
    *ret = v_obj(T_ARRAY, a);
    for (int i = 0; i < 4; i++) if (array_push(vm, a, v_int(v[i]))) return 1;
    return 0;
}
static int z_glyph(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Size *z = (Size *)AS_NATIVE(argv[0])->data;
    if (argv[1].type != T_INT) return vm_set_error(vm, E_TYPE, "expected a glyph number");
    Glyph g;
    *ret = v_nil();
    if (argv[1].as.i < 0 || argv[1].as.i >= z->s.f->nglyphs) return 0;
    const int bad = font_glyph(&z->s, (int)argv[1].as.i, &g);
    if (bad == 2) return out_of_memory(vm);
    if (bad) return 0;
    SArray *a = vm_new_array(vm, 6);
    if (!a) { free(g.px); return out_of_memory(vm); }
    *ret = v_obj(T_ARRAY, a);
    const int v[5] = {g.w, g.h, g.left, g.top, g.adv};
    int e = 0;
    for (int i = 0; i < 5; i++) e |= array_push(vm, a, v_int(v[i]));
    if (!e && g.px) {
        const SpValue px = typed_u8_from(vm, g.px, (size_t)g.w * (size_t)g.h);
        e = px.type == T_NATIVE ? array_push(vm, a, px) : out_of_memory(vm);
    } else if (!e) e = array_push(vm, a, v_nil());
    free(g.px);
    return e;
}
static int z_kern(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    const Size *z = (const Size *)AS_NATIVE(argv[0])->data;
    if (argv[1].type != T_INT || argv[2].type != T_INT) return vm_set_error(vm, E_TYPE, "expected two glyph numbers");
    *ret = v_int(z->s.f->kern.len ? kern_px(z->s.f, &z->s, (int)argv[1].as.i, (int)argv[2].as.i) : 0);
    return 0;
}
static const NativeDesc size_methods[] = {{"metrics", 1, 1, z_metrics}, {"glyph", 2, 2, z_glyph}, {"kern", 3, 3, z_kern}, {NULL, 0, 0, NULL}};
static const NativeClass size_class = {"font size", size_methods, size_release, size_trace};

static int f_index(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[1].type != T_INT) return vm_set_error(vm, E_TYPE, "expected a code point");
    const int64_t c = argv[1].as.i;
    *ret = v_int(c < 0 || c > 0xFFFFFFFFLL ? 0 : font_index(&((const Face *)AS_NATIVE(argv[0])->data)->f, (uint32_t)c));
    return 0;
}
static int f_count(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)vm; (void)argc; *ret = v_int(((const Face *)AS_NATIVE(argv[0])->data)->f.nglyphs); return 0; }
static int f_sized(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[1].type != T_INT || argv[2].type != T_INT || argv[2].as.i < 0 || argv[2].as.i > 3) return vm_set_error(vm, E_TYPE, "expected a size and a hinting mode");
    if (argv[1].as.i < 1 || argv[1].as.i > 4096) return vm_set_error(vm, E_VALUE, "font size out of range");
    SNativeObj *o = vm_new_native_obj(vm, &size_class, sizeof(Size));
    if (!o) return out_of_memory(vm);
    Size *z = (Size *)o->data;
    memset(z, 0, sizeof *z);
    z->face = argv[0];
    *ret = v_obj(T_NATIVE, o);
    gc_wb(vm, &o->h, argv[0]);
    return sized_open(&z->s, &((const Face *)AS_NATIVE(argv[0])->data)->f, (int)argv[1].as.i, (int)argv[2].as.i) ? out_of_memory(vm) : 0;
}
static const NativeDesc face_methods[] = {{"index", 2, 2, f_index}, {"count", 1, 1, f_count}, {"sized", 3, 3, f_sized}, {NULL, 0, 0, NULL}};
static const NativeClass face_class = {"font face", face_methods, face_release, NULL};

static int t_open(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const uint8_t *p;
    size_t n;
    if (argv[0].type == T_STRING) { p = (const uint8_t *)AS_STR(argv[0])->dp; n = (size_t)AS_STR(argv[0])->len; }
    else if (typed_is(argv[0]) && typed_kind(argv[0]) == TK_U8) { p = typed_u8_data(argv[0]); n = (size_t)typed_len(argv[0]); }
    else return vm_set_error(vm, E_TYPE, "expected bytes, not %s", type_name(argv[0]));
    SNativeObj *o = vm_new_native_obj(vm, &face_class, sizeof(Face));
    if (!o) return out_of_memory(vm);
    Face *f = (Face *)o->data;
    memset(f, 0, sizeof *f);
    *ret = v_obj(T_NATIVE, o);
    f->bytes = malloc(n + 1);
    if (!f->bytes) return out_of_memory(vm);
    if (n) memcpy(f->bytes, p, n);
    const char *e = font_open(&f->f, f->bytes, n, argc > 1 && argv[1].type == T_INT ? (int)argv[1].as.i : 0);
    if (e) *ret = v_obj(T_STRING, vm_new_string(vm, e, strlen(e)));
    return 0;
}
static int t_blank(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    Canvas *c = canvas_peek(argv[0]);
    if (!c) return vm_set_error(vm, E_TYPE, "expected a canvas");
    for (size_t i = 0, n = (size_t)c->w * (size_t)c->h; i < n; i++) c->px[i] = 0xFFFFFF;
    return 0;
}
static int t_stamp(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    Canvas *c = canvas_peek(argv[0]);
    if (!c || argv[1].type != T_INT || argv[2].type != T_INT || argv[3].type != T_INT || !typed_is(argv[4]) || typed_kind(argv[4]) != TK_U8) return vm_set_error(vm, E_TYPE, "expected a canvas, three integers and bytes");
    const int64_t x = argv[1].as.i, y = argv[2].as.i, w = argv[3].as.i, n = typed_len(argv[4]);
    if (w < 1 || n % w || x < 0 || y < 0 || w > c->w || n / w > c->h || x > c->w - w || y > c->h - n / w) return vm_set_error(vm, E_INDEX, "outside the canvas");
    const uint8_t *p = typed_u8_data(argv[4]);
    for (int64_t i = 0; i < n; i++) c->px[(y + i / w) * c->w + x + i % w] = (uint32_t)p[i] << 24 | 0xFFFFFF;
    return 0;
}
const NativeDesc lib_ttf_fns[] = {{"blank", 1, 1, t_blank}, {"stamp", 5, 5, t_stamp}, {"open", 1, 2, t_open}, {NULL, 0, 0, NULL}};
