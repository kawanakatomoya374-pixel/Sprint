/* _love: the few pieces of the `love` module that are awkward in Sprint itself: the random generator of LÖVE (64-bit wrapping arithmetic),
 * gradient noise, and calls that ignore surplus arguments (a callback may take fewer parameters than LÖVE passes). */
#include "canvas.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#elif !defined(__wasm__)
#include <unistd.h>
#endif

static int num(VM *vm, SpValue v, double *out) {
    if (v.type == T_INT) *out = (double)v.as.i;
    else if (v.type == T_FLOAT) *out = v.as.f;
    else return vm_set_error(vm, E_TYPE, "expected a number, not %s", type_name(v));
    return 0;
}

/* xorshift64* seeded through Wang's 64-bit hash, as love.math does: the same seed gives the same numbers */
static uint64_t wang(uint64_t k) {
    k = ~k + (k << 21);
    k ^= k >> 24;
    k = k + (k << 3) + (k << 8);
    k ^= k >> 14;
    k = k + (k << 2) + (k << 4);
    k ^= k >> 28;
    return k + (k << 31);
}
/* seed(low, high) -> state */
static int l_seed(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    uint64_t s;
    if (argv[0].type != T_INT || argv[1].type != T_INT) return vm_set_error(vm, E_TYPE, "a seed is made of ints");
    s = ((uint64_t)argv[1].as.i << 32) | ((uint64_t)argv[0].as.i & 0xFFFFFFFFu);
    do s = wang(s); while (s == 0);
    *ret = v_int((int64_t)s);
    return 0;
}
/* rand(box[, n or a, b]) -> a float in [0, 1), or as random(n), random(a, b); box is an array whose first element is the state */
static int l_rand(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    while (argc > 1 && argv[argc - 1].type == T_NIL) argc--;
    SpValue st;
    uint64_t x, r;
    union { uint64_t i; double d; } u;
    if (argv[0].type != T_ARRAY || AS_ARRAY(argv[0])->len < 1 || (st = array_get(AS_ARRAY(argv[0]), 0)).type != T_INT)
        return vm_set_error(vm, E_TYPE, "rand needs an array holding the state");
    x = (uint64_t)st.as.i;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    r = x * UINT64_C(2685821657736338717);
    u.i = (UINT64_C(0x3FF) << 52) | (r >> 12);
    if (argc == 1) *ret = v_float(u.d - 1.0);
    else if (lua_random_in(vm, u.d - 1.0, argc - 1, argv + 1, ret)) return 1;
    array_set(vm, AS_ARRAY(argv[0]), 0, v_int((int64_t)x));
    return 0;
}

/* the state of the generator behind love.math.random; random_state(v) sets it */
static int l_random_state(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    if (argc > 0 && argv[0].type != T_INT) return vm_set_error(vm, E_TYPE, "a state is an int");
    const uint64_t v = argc > 0 ? (uint64_t)argv[0].as.i : 0U;
    *ret = v_int((int64_t)love_rng_state(vm, argc > 0 ? &v : NULL));
    return 0;
}

/* Perlin's improved noise and Gustavson's simplex noise, with Perlin's permutation; in single precision like LÖVE's, so that worlds made from it are the same */
static const unsigned char perm[256] = {
    151,160,137,91,90,15,131,13,201,95,96,53,194,233,7,225,140,36,103,30,69,142,8,99,37,240,21,10,23,190,6,148,247,120,234,75,0,26,197,62,94,252,
    219,203,117,35,11,32,57,177,33,88,237,149,56,87,174,20,125,136,171,168,68,175,74,165,71,134,139,48,27,166,77,146,158,231,83,111,229,122,60,
    211,133,230,220,105,92,41,55,46,245,40,244,102,143,54,65,25,63,161,1,216,80,73,209,76,132,187,208,89,18,169,200,196,135,130,116,188,159,86,
    164,100,109,198,173,186,3,64,52,217,226,250,124,123,5,202,38,147,118,126,255,82,85,212,207,206,59,227,47,16,58,17,182,189,28,42,223,183,170,
    213,119,248,152,2,44,154,163,70,221,153,101,155,167,43,172,9,129,22,39,253,19,98,108,110,79,113,224,232,178,185,112,104,218,246,97,228,251,
    34,242,193,238,210,144,12,191,179,162,241,81,51,145,235,249,14,239,107,49,192,214,31,181,199,106,157,184,84,204,176,115,121,50,45,127,4,150,
    254,138,236,205,93,222,114,67,29,24,72,243,141,128,195,78,66,215,61,156,180};
static inline int P(int64_t i) { return perm[(uint64_t)i & 255]; }
static inline float fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
static inline float lerp(float t, float a, float b) { return a + t * (b - a); }
static inline int64_t ifl(float v) { const int64_t i = (int64_t)v; return (float)i < v ? i : i - 1; }      /* one less than a whole number, as there */
static float g1(int h, float x) { const float g = 1.0f + (float)(h & 7); return ((h & 8) ? -g : g) * x; }
static float g2(int h, float x, float y) {
    const int q = h & 7;
    const float u = q < 4 ? x : y, v = q < 4 ? y : x;
    return ((q & 1) ? -u : u) + ((q & 2) ? -2.0f * v : 2.0f * v);
}
static float g3(int h, float x, float y, float z) {
    const int q = h & 15;
    const float u = q < 8 ? x : y, v = q < 4 ? y : (q == 12 || q == 14) ? x : z;
    return ((q & 1) ? -u : u) + ((q & 2) ? -v : v);
}
static float g4(int h, float x, float y, float z, float t) {
    const int q = h & 31;
    const float u = q < 24 ? x : y, v = q < 16 ? y : z, w = q < 8 ? z : t;
    return ((q & 1) ? -u : u) + ((q & 2) ? -v : v) + ((q & 4) ? -w : w);
}
static float simplex1(float x) {
    const int64_t i0 = ifl(x);
    const float x0 = x - (float)i0, x1 = x0 - 1.0f;
    float t0 = 1.0f - x0 * x0, t1 = 1.0f - x1 * x1;
    t0 *= t0; t1 *= t1;
    return 0.395f * (t0 * t0 * g1(P(i0), x0) + t1 * t1 * g1(P(i0 + 1), x1));
}
static float simplex2(float x, float y) {
    const double F2 = 0.366025403, G2 = 0.211324865;
    const float s = (float)((double)(x + y) * F2);
    const int64_t i = ifl(x + s), j = ifl(y + s);
    const float t = (float)((double)(float)(i + j) * G2), x0 = x - ((float)i - t), y0 = y - ((float)j - t);
    const int i1 = x0 > y0, j1 = !i1;
    const float x1 = (float)((double)(x0 - (float)i1) + G2), y1 = (float)((double)(y0 - (float)j1) + G2);
    const float x2 = (float)((double)(x0 - 1.0f) + 2.0 * G2), y2 = (float)((double)(y0 - 1.0f) + 2.0 * G2);
    float n = 0.0f, q;
    q = 0.5f - x0 * x0 - y0 * y0; if (q > 0.0f) { q *= q; n += q * q * g2(P(i + P(j)), x0, y0); }
    q = 0.5f - x1 * x1 - y1 * y1; if (q > 0.0f) { q *= q; n += q * q * g2(P(i + i1 + P(j + j1)), x1, y1); }
    q = 0.5f - x2 * x2 - y2 * y2; if (q > 0.0f) { q *= q; n += q * q * g2(P(i + 1 + P(j + 1)), x2, y2); }
    return 45.23f * n;
}
static float perlin3(float x, float y, float z) {
    const int64_t i = ifl(x), j = ifl(y), k = ifl(z);
    const float a = x - (float)i, b = y - (float)j, c = z - (float)k, u = fade(a), v = fade(b), w = fade(c);
    float r[2][2];
    for (int p = 0; p < 2; p++)
        for (int q = 0; q < 2; q++)
            r[p][q] = lerp(w, g3(P(i + p + P(j + q + P(k))), a - (float)p, b - (float)q, c), g3(P(i + p + P(j + q + P(k + 1))), a - (float)p, b - (float)q, c - 1.0f));
    return 0.936f * lerp(u, lerp(v, r[0][0], r[0][1]), lerp(v, r[1][0], r[1][1]));
}
static float perlin4(float x, float y, float z, float t) {
    const int64_t i = ifl(x), j = ifl(y), k = ifl(z), l = ifl(t);
    const float a = x - (float)i, b = y - (float)j, c = z - (float)k, d = t - (float)l, w = fade(c), f = fade(d);
    float r[2][2];
    for (int p = 0; p < 2; p++)
        for (int q = 0; q < 2; q++) {
            float s[2];
            for (int m = 0; m < 2; m++)
                s[m] = lerp(f, g4(P(i + p + P(j + q + P(k + m + P(l)))), a - (float)p, b - (float)q, c - (float)m, d), g4(P(i + p + P(j + q + P(k + m + P(l + 1)))), a - (float)p, b - (float)q, c - (float)m, d - 1.0f));
            r[p][q] = lerp(w, s[0], s[1]);
        }
    return 0.87f * lerp(fade(a), lerp(fade(b), r[0][0], r[0][1]), lerp(fade(b), r[1][0], r[1][1]));
}
/* noise(x[, y[, z[, w]]]) -> 0..1 */
static int l_noise(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    double v[4] = {0};
    float n;
    if (argc > 4) argc = 4;
    while (argc > 0 && argv[argc - 1].type == T_NIL) argc--;
    if (argc == 0) return vm_set_error(vm, E_TYPE, "bad argument #1 to 'noise' (number expected, got no value)");
    for (int i = 0; i < argc; i++) {
        if (num(vm, argv[i], &v[i])) return 1;
        if (!(fabs(v[i]) < 1e15)) return vm_set_error(vm, E_VALUE, "noise: coordinate out of range");
    }
    const float a = (float)v[0], b = argc > 1 ? (float)v[1] : 0.0f, c = argc > 2 ? (float)v[2] : 0.0f, d = argc > 3 ? (float)v[3] : 0.0f;
    n = argc == 1 ? simplex1(a) : argc == 2 ? simplex2(a, b) : argc == 3 ? perlin3(a, b, c) : perlin4(a, b, c, d);
    *ret = v_float((double)(n * 0.5f + 0.5f));
    return 0;
}

/* call(f, args): f with as many of the arguments as it takes */
static int l_call(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    SpValue a[16];
    int n;
    if (argv[1].type != T_ARRAY || AS_ARRAY(argv[1])->len > 16) return vm_set_error(vm, E_TYPE, "call needs an array of at most 16 arguments");
    n = (int)AS_ARRAY(argv[1])->len;
    for (int i = 0; i < n; i++) a[i] = array_get(AS_ARRAY(argv[1]), i);
    if (argv[0].type == T_FUNCTION && AS_FUNC(argv[0])->proto) {
        const Proto *p = AS_FUNC(argv[0])->proto;
        if (!p->has_rest && n > p->nparams) n = p->nparams;
    }
    return vm_call(vm, argv[0], n, a, ret);
}

/* list(v): a table with the keys 1, 2, ... (a Lua list) as an array, its elements likewise; anything else stays what it is */
static int to_list(VM *vm, SpValue v, SpValue *out, int depth) {
    *out = v;
    if (depth > 8) return 0;
    if (v.type == T_ARRAY) {
        const SArray *a = AS_ARRAY(v);
        int any = 0;
        for (int64_t i = 0; i < a->len && !any; i++) any = array_get(a, i).type == T_TABLE;
        if (!any) return 0;
    } else if (v.type != T_TABLE) return 0;
    SArray *r = vm_new_array(vm, 0);
    SpValue *slot = vm->sp;
    if (slot + 8 > vm->stack_end) return vm_set_error(vm, E_RUNTIME, "a list nested too deeply");
    slot[0] = v_obj(T_ARRAY, r);
    vm->sp++;
    int rc = 0;
    for (int64_t i = 0; !rc; i++) {
        SpValue e, c;
        int found = 1;
        if (v.type == T_ARRAY) {
            if (i >= AS_ARRAY(v)->len) break;
            e = array_get(AS_ARRAY(v), i);
        } else if (table_get(vm, AS_TABLE(v), v_int(i + 1), &e, &found)) { rc = 1; break; }
        else if (!found) break;
        rc = to_list(vm, e, &c, depth + 1) || array_push(vm, r, c);
    }
    vm->sp = slot;
    if (!rc && (r->len > 0 || v.type == T_ARRAY || table_count(AS_TABLE(v)) == 0)) *out = v_obj(T_ARRAY, r);
    return rc;
}
static int l_list(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; return to_list(vm, argv[0], ret, 0); }
/* flat([[a, b, ...]]) = [a, b, ...]: the values of a function that takes them one by one or as one list */
static int l_flat(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "flat() needs an array");
    const SArray *a = AS_ARRAY(argv[0]);
    if (a->len == 1) {
        const SpValue v = array_get(a, 0);
        if (v.type == T_ARRAY || v.type == T_TABLE) return to_list(vm, v, ret, 0);
    }
    if (a->len == 0 || array_get(a, 0).type != T_TABLE) { *ret = argv[0]; return 0; }
    return to_list(vm, argv[0], ret, 0);
}
/* table(a): an array as a table with the keys 1, 2, ..., its elements likewise */
static int from_list(VM *vm, SpValue v, SpValue *out, int depth) {
    *out = v;
    if (v.type != T_ARRAY || depth > 8) return 0;
    SpValue *slot = vm->sp;
    if (slot + 8 > vm->stack_end) return vm_set_error(vm, E_RUNTIME, "a list nested too deeply");
    STable *t = vm_new_table(vm, AS_ARRAY(v)->len);
    slot[0] = v_obj(T_TABLE, t);
    vm->sp++;
    int rc = 0;
    for (int64_t i = 0; i < AS_ARRAY(v)->len && !rc; i++) {
        SpValue c;
        rc = from_list(vm, array_get(AS_ARRAY(v), i), &c, depth + 1);
        if (!rc && c.type != T_NIL) rc = table_set(vm, t, v_int(i + 1), c);
    }
    vm->sp = slot;
    if (!rc) *out = slot[0];
    return rc;
}
static int l_table(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)argc; return from_list(vm, argv[0], ret, 0); }

static SpValue text(VM *vm, const char *b) { return v_obj(T_STRING, vm_new_string(vm, b, strlen(b))); }
/* where(level) -> "file:line: " of a caller, or nil */
static int l_where(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    const char *file;
    int line;
    char b[600];
    *ret = v_nil();
    if (argv[0].type != T_INT || argv[0].as.i < 1 || argv[0].as.i > 1000 || !vm_where(vm, (int)argv[0].as.i, &file, &line)) return 0;
    const char *cut = strrchr(file, '/');
    snprintf(b, sizeof b, "%.500s:%d: ", cut ? cut + 1 : file, line);
    *ret = text(vm, b);
    return 0;
}
/* brief(x) -> as C++ streams and %g write a number: six digits */
static int l_brief(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    double d;
    char b[40];
    if (num(vm, argv[0], &d)) return 1;
    snprintf(b, sizeof b, "%g", d);
    *ret = text(vm, b);
    return 0;
}
/* how many processors the computer has */
static int l_cpus(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    int n = 1;
    (void)argc; (void)argv;
    if (!vm->deterministic) {
#if defined(_WIN32)
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        n = (int)si.dwNumberOfProcessors;
#elif !defined(__wasm__)
        n = (int)sysconf(_SC_NPROCESSORS_ONLN);
#endif
    }
    *ret = v_int(n < 1 ? 1 : n);
    return 0;
}
/* power() -> [state, percent, seconds left]: "battery", "nobattery", "charging", "charged" or "unknown" */
#if defined(__linux__)
static int power_file(int k, const char *name, char *out, int cap) {
    char path[96];
    (void)snprintf(path, sizeof path, "/sys/class/power_supply/BAT%d/%s", k, name);
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    const int ok = fgets(out, cap, f) != NULL;
    (void)fclose(f);
    if (ok) out[strcspn(out, "\n")] = 0;
    return ok;
}
#endif
static int l_power(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const char *state = "unknown";
    int percent = -1, left = -1;
    (void)argc; (void)argv;
    if (!vm->deterministic) {
#if defined(_WIN32)
        SYSTEM_POWER_STATUS p;
        if (GetSystemPowerStatus(&p)) {
            state = p.BatteryFlag == 255 ? "unknown" : p.BatteryFlag & 128 ? "nobattery" : p.ACLineStatus != 1 ? "battery" : p.BatteryFlag & 8 ? "charging" : "charged";
            if (p.BatteryLifePercent <= 100 && !(p.BatteryFlag & 128)) percent = p.BatteryLifePercent;
            if (p.BatteryLifeTime != 0xffffffffU && p.BatteryLifeTime < 1000000) left = (int)p.BatteryLifeTime;
        }
#elif defined(__linux__)
        char s[32];
        state = "nobattery";
        for (int k = 0; k < 4; k++) if (power_file(k, "status", s, (int)sizeof s)) {
            state = !strcmp(s, "Discharging") ? "battery" : !strcmp(s, "Charging") ? "charging" : !strcmp(s, "Full") || !strcmp(s, "Not charging") ? "charged" : "unknown";
            if (power_file(k, "capacity", s, (int)sizeof s)) percent = atoi(s);
            break;
        }
#endif
    }
    SArray *a = vm_new_array(vm, 3);
    *ret = v_obj(T_ARRAY, a);
    if (array_push(vm, a, v_obj(T_STRING, vm_new_string(vm, state, strlen(state)))) || array_push(vm, a, percent < 0 ? v_nil() : v_int(percent))) return 1;
    return array_push(vm, a, left < 0 ? v_nil() : v_int(left));
}
/* sprite(data, i, args, from, x, y, w, h, colour): the 17 numbers of sprite i of a batch, from the arguments x, y, r, sx, sy, ox, oy, kx, ky
 * after args[from], the part of the picture and the colour (nil: white); false: these are not numbers */
static int l_sprite(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_ARRAY || argv[1].type != T_INT || argv[2].type != T_ARRAY || argv[3].type != T_INT) return vm_set_error(vm, E_TYPE, "sprite() needs arrays");
    SArray *d = AS_ARRAY(argv[0]);
    const SArray *a = AS_ARRAY(argv[2]);
    const int64_t at = argv[1].as.i * 17, from = argv[3].as.i;
    SpValue v[17];
    *ret = v_bool(0);
    if (at < 0 || at > d->len || from < 0) return 0;
    v[0] = v[1] = v[2] = v[5] = v[6] = v[7] = v[8] = v_int(0);
    v[3] = v_int(1);
    v[4] = v_nil();
    for (int64_t i = 0; i < 9 && from + i < a->len; i++) {
        const SpValue e = array_get(a, from + i);
        if (e.type == T_INT || e.type == T_FLOAT) v[i] = e;
        else if (e.type != T_NIL) return 0;
    }
    if (v[4].type == T_NIL) v[4] = v[3];
    for (int i = 0; i < 4; i++) v[9 + i] = argv[4 + i];
    for (int i = 0; i < 4; i++) v[13 + i] = argv[8].type == T_ARRAY && AS_ARRAY(argv[8])->len > i ? array_get(AS_ARRAY(argv[8]), i) : v_int(1);
    *ret = v_bool(1);
    for (int i = 0; i < 17; i++) {
        if (v[i].type == T_INT) v[i] = v_float((double)v[i].as.i);
        if (at + i < d->len) array_set(vm, d, at + i, v[i]);
        else if (array_push(vm, d, v[i])) return 1;
    }
    return 0;
}
/* add_sprite(data, i, x, y, r, sx, sy, ox, oy, kx, ky, qx, qy, qw, qh) -> the same for a white sprite that is new, its arguments not in a list */
static int l_add_sprite(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    static const double usual[9] = {0, 0, 0, 1, 1, 0, 0, 0, 0};
    double v[17];
    *ret = v_bool(0);
    if (argv[0].type != T_ARRAY || argv[1].type != T_INT) return 0;
    SArray *d = AS_ARRAY(argv[0]);
    if (argv[1].as.i * 17 != d->len) return 0;
    for (int i = 0; i < 13; i++) {
        const SpValue e = argv[2 + i];
        if (e.type == T_FLOAT) v[i] = e.as.f;
        else if (e.type == T_INT) v[i] = (double)e.as.i;
        else if (e.type == T_NIL && i < 9) v[i] = i == 4 ? v[3] : usual[i];
        else return 0;
    }
    v[13] = v[14] = v[15] = v[16] = 1.0;
    *ret = v_bool(1);
    if (d->len > 0 && d->h.xt == T_FLOAT && array_packed(d)) {
        if (array_reserve(vm, d, d->len + 17)) return 1;
        memcpy((double *)d->data + d->len, v, sizeof v);
        d->len += 17;
        return 0;
    }
    for (int i = 0; i < 17; i++) if (array_push(vm, d, v_float(v[i]))) return 1;
    return 0;
}
/* triangulate([x1, y1, x2, y2, ...]) -> [[x1, y1, x2, y2, x3, y3], ...] or nil: ears are cut off, in the order and with the single precision of
 * LÖVE (so that outlines that touch themselves come out the same) */
typedef struct Pt { float x, y; } Pt;
static int left_turn(Pt a, Pt b, Pt c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) >= 0.0f; }
static int same_side(Pt a, Pt b, Pt c, Pt d) {
    const float px = d.x - c.x, py = d.y - c.y;
    const float l = px * (a.y - c.y) - py * (a.x - c.x), m = px * (b.y - c.y) - py * (b.x - c.x);
    return l * m >= 0.0f;
}
/* convex([x1, y1, ...]): all corners turn the same way */
static int l_convex(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "convex() needs an array");
    const SArray *a = AS_ARRAY(argv[0]);
    const int64_t n = a->len / 2;
    *ret = v_bool(0);
    if (n < 3) return 0;
    Pt p[3];      /* the last three corners */
    float first = 0.0f;
    for (int64_t i = 0; i < n + 2; i++) {
        double x, y;
        const int64_t k = i < 2 ? n - 2 + i : i - 2;
        if (num(vm, array_get(a, k * 2), &x) || num(vm, array_get(a, k * 2 + 1), &y)) return 1;
        p[0] = i > 0 ? p[1] : (Pt){0, 0}; p[1] = i > 0 ? p[2] : (Pt){0, 0}; p[2] = (Pt){(float)x, (float)y};
        if (i < 2) continue;
        const float w = (p[1].x - p[0].x) * (p[2].y - p[1].y) - (p[1].y - p[0].y) * (p[2].x - p[1].x);
        if (i == 2) first = w;
        else if (w * first < 0.0f) return 0;
    }
    *ret = v_bool(1);
    return 0;
}
static int push_corners(VM *vm, SArray *out, const Pt *p, const int *q) {
    SArray *t = vm_new_array(vm, 6);
    if (array_push(vm, out, v_obj(T_ARRAY, t))) return 1;
    for (int i = 0; i < 3; i++) if (array_push(vm, t, v_float((double)p[q[i]].x)) || array_push(vm, t, v_float((double)p[q[i]].y))) return 1;
    return 0;
}
static int l_triangulate(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "triangulate() needs an array");
    const SArray *a = AS_ARRAY(argv[0]);
    const int n = a->len / 2 > 1000000 ? 0 : (int)(a->len / 2);
    if (n < 3) return vm_set_error(vm, E_VALUE, "not a polygon");
    Pt *p = malloc((size_t)n * sizeof *p);
    int *next = malloc((size_t)n * 2 * sizeof *next), *prev = next ? next + n : NULL, low = 0, rc = 0, at = n > 3 ? 1 : 0, skipped = 0;
    SArray *out = NULL;
    char *hollow = calloc((size_t)n, 1);
    if (!p || !next || !hollow) { rc = vm_set_error(vm, E_MEMORY, "out of memory"); goto done; }
    for (int i = 0; i < n; i++) {
        double x, y;
        if (num(vm, array_get(a, i * 2), &x) || num(vm, array_get(a, i * 2 + 1), &y)) { rc = 1; goto done; }
        p[i] = (Pt){(float)x, (float)y};
        if (p[i].x < p[low].x || (p[i].x <= p[low].x && p[i].y < p[low].y)) low = i;
        next[i] = i + 1 < n ? i + 1 : 0;
        prev[i] = i ? i - 1 : n - 1;
    }
    if (n == 3) { static const int q[3] = {0, 1, 2}; out = vm_new_array(vm, 1); *ret = v_obj(T_ARRAY, out); rc = push_corners(vm, out, p, q); goto done; }
    if (!left_turn(p[prev[low]], p[low], p[next[low]])) { int *t = next; next = prev; prev = t; }
    for (int i = 0; i < n; i++) hollow[i] = !left_turn(p[prev[i]], p[i], p[next[i]]);
    out = vm_new_array(vm, n - 2);
    *ret = v_obj(T_ARRAY, out);
    for (int left = n; left > 3 && !rc;) {
        const int q[3] = {prev[at], at, next[at]};
        const Pt A = p[q[0]], B = p[q[1]], C = p[q[2]];
        int ear = left_turn(A, B, C);
        for (int i = 0; i < n && ear; i++)
            if (hollow[i] && i != q[0] && i != at && i != q[2] && same_side(p[i], A, B, C) && same_side(p[i], B, A, C) && same_side(p[i], C, A, B)) ear = 0;
        if (ear) {
            rc = push_corners(vm, out, p, q);
            next[q[0]] = q[2];
            prev[q[2]] = q[0];
            hollow[at] = 0;
            left--;
            skipped = 0;
        } else if (++skipped > left) { *ret = v_nil(); goto done; }
        at = q[2];
    }
    if (!rc) { const int q[3] = {prev[at], at, next[at]}; rc = push_corners(vm, out, p, q); }
done:
    free(p); free(next < prev ? next : prev); free(hollow);
    return rc;
}
/* f32(x): a number, or the numbers of an array (a new one), rounded to 32 bits; whatever else stays */
static SpValue to_single(SpValue v) { return v.type == T_FLOAT ? v_float((double)(float)v.as.f) : v; }
static int l_f32(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_ARRAY) { *ret = to_single(argv[0]); return 0; }
    const SArray *a = AS_ARRAY(argv[0]);
    const int64_t n = a->len;
    SArray *o = vm_new_array(vm, n);
    *ret = v_obj(T_ARRAY, o);
    for (int64_t i = 0; i < n; i++) if (array_push(vm, o, to_single(array_get(a, i)))) return 1;
    return 0;
}

static const char *lua_name(SpValue v) {
    return v.type == T_NIL ? "no value" : v.type == T_BOOL ? "boolean" : v.type == T_STRING ? "string" : v.type == T_FUNCTION ? "function" : v.type == T_TABLE || v.type == T_ARRAY ? "table" : "userdata";
}
static int number_arg(VM *vm, SpValue v, int i, const char *fn, double *out) {
    if (v.type == T_FLOAT) *out = v.as.f;
    else if (v.type == T_INT) *out = (double)v.as.i;
    else if (!lua_number(v, out)) return vm_set_error(vm, E_TYPE, "bad argument #%d to '%s' (number expected, got %s)", i, fn, lua_name(v));
    return 0;
}
static int give_matrix(VM *vm, SpValue target, const double *m) {
    Canvas *c = canvas_raw(target);
    if (c) memcpy(c->m, m, sizeof c->m);
    else if (!ren_set(target, m, NULL)) return vm_set_error(vm, E_TYPE, "expected a canvas or a renderer, not %s", type_name(target));
    return 0;
}
static int read_matrix(VM *vm, SpValue v, double *m) {
    const SArray *a = v.type == T_ARRAY ? AS_ARRAY(v) : NULL;
    if (a == NULL || a->len != 6) return vm_set_error(vm, E_TYPE, "a matrix has 6 numbers");
    if (a->h.xt == T_FLOAT && array_packed(a)) memcpy(m, a->data, 6U * sizeof *m);
    else for (int i = 0; i < 6; i++) if (num(vm, array_get(a, i), &m[i])) return 1;
    return 0;
}
/* place(target, m): what is drawn from now on goes through m */
static int l_place(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    double m[6];
    return read_matrix(vm, argv[1], m) || give_matrix(vm, argv[0], m);
}
/* turn(target, m, what, x, y) -> m moved (0), scaled (1, y nil: as x) or rotated (2, by x); the target gets it as well */
static int l_turn(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    static const char *const names[3] = {"translate", "scale", "rotate"};
    double m[6], x, y = 0.0;
    if (read_matrix(vm, argv[1], m)) return 1;
    const SpValue sx = argv[2].type == T_INT && argv[2].as.i == 1 && argv[3].type == T_NIL ? v_int(1) : argv[3];
    const int64_t k = argv[2].type == T_INT && argv[2].as.i >= 0 && argv[2].as.i < 3 ? argv[2].as.i : 0;
    if (number_arg(vm, sx, 1, names[k], &x)) return 1;
    if (k == 1 && argv[4].type == T_NIL) y = x;
    else if (k != 2 && number_arg(vm, argv[4], 2, names[k], &y)) return 1;
    if (k == 0) {
        m[4] = m[0] * x + m[2] * y + m[4];
        m[5] = m[1] * x + m[3] * y + m[5];
    } else if (k == 1) {
        m[0] *= x; m[1] *= x; m[2] *= y; m[3] *= y;
    } else {
        const double c = cos(x), s = sin(x), a = m[0], b = m[1];
        m[0] = a * c + m[2] * s; m[1] = b * c + m[3] * s;
        m[2] = m[2] * c - a * s; m[3] = m[3] * c - b * s;
    }
    if (give_matrix(vm, argv[0], m)) return 1;
    *ret = v_obj(T_ARRAY, vm_new_floats(vm, m, 6));
    return 0;
}
/* tint(target, r, g, b, a) or tint(target, list) -> [r, g, b, a], which is the target's colour from now on */
static int l_tint(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SpValue v[4];
    double c[4];
    for (int i = 0; i < 4; i++) v[i] = i + 1 < argc ? argv[i + 1] : v_nil();
    if (v[0].type == T_TABLE) {   /* its own elements, whatever its metatable says */
        const STable *t = SP_INTS(AS_TABLE(v[0]));
        for (int i = 0; i < 4; i++) { const int64_t e = table_find_int(t, i + 1); v[i] = e >= 0 ? t->ents[e].val : v_nil(); }
    } else if (v[0].type == T_ARRAY) {
        const SArray *a = AS_ARRAY(v[0]);
        for (int i = 0; i < 4; i++) v[i] = i < a->len ? array_get(a, i) : v_nil();
    }
    if (v[3].type == T_NIL) v[3] = v_float(1.0);
    for (int i = 0; i < 4; i++) if (number_arg(vm, v[i], i + 1, "setColor", &c[i])) return 1;
    for (int i = 0; i < 4; i++) c[i] = c[i] > 0.0 ? c[i] < 1.0 ? c[i] : 1.0 : 0.0;
    if (!ren_set(argv[0], NULL, c)) {
        Canvas *k = canvas_raw(argv[0]);
        if (!k) return vm_set_error(vm, E_TYPE, "expected a canvas or a renderer, not %s", type_name(argv[0]));
        canvas_tint(k, c);
    }
    *ret = v_obj(T_ARRAY, vm_new_floats(vm, c, 4));
    return 0;
}

/* shade([r, g, b, a]): what it is as a colour: 0 to 1, in single precision */
static int l_shade(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    double c[4];
    if (argv[0].type != T_ARRAY || AS_ARRAY(argv[0])->len != 4) return vm_set_error(vm, E_TYPE, "a colour has 4 numbers");
    for (int i = 0; i < 4; i++) {
        if (number_arg(vm, array_get(AS_ARRAY(argv[0]), i), i + 1, "setColor", &c[i])) return 1;
        c[i] = c[i] > 0.0 ? c[i] < 1.0 ? (double)(float)c[i] : 1.0 : 0.0;
    }
    *ret = v_obj(T_ARRAY, vm_new_floats(vm, c, 4));
    return 0;
}

const NativeDesc lib_love_fns[] = {
    {"shade", 1, 1, l_shade},
    {"place", 2, 2, l_place}, {"add_sprite", 15, 15, l_add_sprite}, {"turn", 5, 5, l_turn}, {"tint", 2, 5, l_tint},
    {"f32", 1, 1, l_f32},
    {"triangulate", 1, 1, l_triangulate}, {"convex", 1, 1, l_convex},
    {"sprite", 9, 9, l_sprite},
    {"power", 0, 0, l_power},
    {"cpus", 0, 0, l_cpus},
    {"where", 1, 1, l_where}, {"brief", 1, 1, l_brief},
    {"list", 1, 1, l_list}, {"flat", 1, 1, l_flat}, {"table", 1, 1, l_table},
    {"seed", 2, 2, l_seed}, {"rand", 1, 3, l_rand}, {"random", 0, -1, love_random}, {"random_state", 0, 1, l_random_state}, {"noise", 0, -1, l_noise}, {"call", 2, 2, l_call}, {NULL, 0, 0, NULL}};
/* those compiled code may call directly: they run no program code, and one that fails has changed nothing (they may allocate) */
int love_pure_native(const NativeDesc *d) {
    return d >= lib_love_fns && d < lib_love_fns + sizeof lib_love_fns / sizeof lib_love_fns[0] - 1 && d->fn != l_call;
}
