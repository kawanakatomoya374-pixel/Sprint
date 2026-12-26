/* _love: the few pieces of the `love` module that are awkward in Sprint itself: the random generator of LÖVE (64-bit wrapping arithmetic),
 * gradient noise, and calls that ignore surplus arguments (a callback may take fewer parameters than LÖVE passes). */
#include "sp.h"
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
/* rand(box) -> a float in [0, 1); box is an array whose first element is the state */
static int l_rand(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    SpValue st;
    uint64_t x, r;
    union { uint64_t i; double d; } u;
    if (argv[0].type != T_ARRAY || AS_ARRAY(argv[0])->len < 1 || (st = array_get(AS_ARRAY(argv[0]), 0)).type != T_INT)
        return vm_set_error(vm, E_TYPE, "rand needs an array holding the state");
    x = (uint64_t)st.as.i;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    array_set(vm, AS_ARRAY(argv[0]), 0, v_int((int64_t)x));
    r = x * UINT64_C(2685821657736338717);
    u.i = (UINT64_C(0x3FF) << 52) | (r >> 12);
    *ret = v_float(u.d - 1.0);
    return 0;
}

/* Perlin's improved noise and Gustavson's simplex noise, with Perlin's permutation */
static const unsigned char perm[256] = {
    151,160,137,91,90,15,131,13,201,95,96,53,194,233,7,225,140,36,103,30,69,142,8,99,37,240,21,10,23,190,6,148,247,120,234,75,0,26,197,62,94,252,
    219,203,117,35,11,32,57,177,33,88,237,149,56,87,174,20,125,136,171,168,68,175,74,165,71,134,139,48,27,166,77,146,158,231,83,111,229,122,60,
    211,133,230,220,105,92,41,55,46,245,40,244,102,143,54,65,25,63,161,1,216,80,73,209,76,132,187,208,89,18,169,200,196,135,130,116,188,159,86,
    164,100,109,198,173,186,3,64,52,217,226,250,124,123,5,202,38,147,118,126,255,82,85,212,207,206,59,227,47,16,58,17,182,189,28,42,223,183,170,
    213,119,248,152,2,44,154,163,70,221,153,101,155,167,43,172,9,129,22,39,253,19,98,108,110,79,113,224,232,178,185,112,104,218,246,97,228,251,
    34,242,193,238,210,144,12,191,179,162,241,81,51,145,235,249,14,239,107,49,192,214,31,181,199,106,157,184,84,204,176,115,121,50,45,127,4,150,
    254,138,236,205,93,222,114,67,29,24,72,243,141,128,195,78,66,215,61,156,180};
static inline int P(int64_t i) { return perm[(uint64_t)i & 255]; }
static inline double fade(double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); }
static inline double lerp(double t, double a, double b) { return a + t * (b - a); }
static inline int64_t ifl(double v) { const double r = floor(v); return (int64_t)r; }
static double g1(int h, double x) { const double g = 1.0 + (h & 7); return ((h & 8) ? -g : g) * x; }
static double g2(int h, double x, double y) {
    const int q = h & 7;
    const double u = q < 4 ? x : y, v = q < 4 ? y : x;
    return ((q & 1) ? -u : u) + ((q & 2) ? -2.0 * v : 2.0 * v);
}
static double g3(int h, double x, double y, double z) {
    const int q = h & 15;
    const double u = q < 8 ? x : y, v = q < 4 ? y : (q == 12 || q == 14) ? x : z;
    return ((q & 1) ? -u : u) + ((q & 2) ? -v : v);
}
static double g4(int h, double x, double y, double z, double t) {
    const int q = h & 31;
    const double u = q < 24 ? x : y, v = q < 16 ? y : z, w = q < 8 ? z : t;
    return ((q & 1) ? -u : u) + ((q & 2) ? -v : v) + ((q & 4) ? -w : w);
}
static double simplex1(double x) {
    const int64_t i0 = ifl(x);
    const double x0 = x - (double)i0, x1 = x0 - 1.0;
    double t0 = 1.0 - x0 * x0, t1 = 1.0 - x1 * x1;
    t0 *= t0; t1 *= t1;
    return 0.395 * (t0 * t0 * g1(P(i0), x0) + t1 * t1 * g1(P(i0 + 1), x1));
}
static double simplex2(double x, double y) {
    const double F2 = 0.366025403784438646763, G2 = 0.211324865405187117745, s = (x + y) * F2;
    const int64_t i = ifl(x + s), j = ifl(y + s);
    const double t = (double)(i + j) * G2, x0 = x - ((double)i - t), y0 = y - ((double)j - t);
    const int i1 = x0 > y0, j1 = !i1;
    const double x1 = x0 - i1 + G2, y1 = y0 - j1 + G2, x2 = x0 - 1.0 + 2.0 * G2, y2 = y0 - 1.0 + 2.0 * G2;
    double n = 0.0, q;
    q = 0.5 - x0 * x0 - y0 * y0; if (q > 0.0) { q *= q; n += q * q * g2(P(i + P(j)), x0, y0); }
    q = 0.5 - x1 * x1 - y1 * y1; if (q > 0.0) { q *= q; n += q * q * g2(P(i + i1 + P(j + j1)), x1, y1); }
    q = 0.5 - x2 * x2 - y2 * y2; if (q > 0.0) { q *= q; n += q * q * g2(P(i + 1 + P(j + 1)), x2, y2); }
    return 45.23 * n;
}
static double perlin3(double x, double y, double z) {
    const int64_t i = ifl(x), j = ifl(y), k = ifl(z);
    const double a = x - (double)i, b = y - (double)j, c = z - (double)k, u = fade(a), v = fade(b), w = fade(c);
    double r[2][2];
    for (int p = 0; p < 2; p++)
        for (int q = 0; q < 2; q++)
            r[p][q] = lerp(w, g3(P(i + p + P(j + q + P(k))), a - p, b - q, c), g3(P(i + p + P(j + q + P(k + 1))), a - p, b - q, c - 1.0));
    return 0.936 * lerp(u, lerp(v, r[0][0], r[0][1]), lerp(v, r[1][0], r[1][1]));
}
static double perlin4(double x, double y, double z, double t) {
    const int64_t i = ifl(x), j = ifl(y), k = ifl(z), l = ifl(t);
    const double a = x - (double)i, b = y - (double)j, c = z - (double)k, d = t - (double)l, w = fade(c), f = fade(d);
    double r[2][2];
    for (int p = 0; p < 2; p++)
        for (int q = 0; q < 2; q++) {
            double s[2];
            for (int m = 0; m < 2; m++)
                s[m] = lerp(f, g4(P(i + p + P(j + q + P(k + m + P(l)))), a - p, b - q, c - m, d), g4(P(i + p + P(j + q + P(k + m + P(l + 1)))), a - p, b - q, c - m, d - 1.0));
            r[p][q] = lerp(w, s[0], s[1]);
        }
    return 0.87 * lerp(fade(a), lerp(fade(b), r[0][0], r[0][1]), lerp(fade(b), r[1][0], r[1][1]));
}
/* noise(x[, y[, z[, w]]]) -> 0..1 */
static int l_noise(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    double v[4], n;
    for (int i = 0; i < argc; i++) {
        if (num(vm, argv[i], &v[i])) return 1;
        if (!(fabs(v[i]) < 1e15)) return vm_set_error(vm, E_VALUE, "noise: coordinate out of range");
    }
    n = argc == 1 ? simplex1(v[0]) : argc == 2 ? simplex2(v[0], v[1]) : argc == 3 ? perlin3(v[0], v[1], v[2]) : perlin4(v[0], v[1], v[2], v[3]);
    *ret = v_float(n * 0.5 + 0.5);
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
        if (at + i < d->len) array_set(vm, d, at + i, v[i]);
        else if (array_push(vm, d, v[i])) return 1;
    }
    return 0;
}
const NativeDesc lib_love_fns[] = {
    {"sprite", 9, 9, l_sprite},
    {"power", 0, 0, l_power},
    {"cpus", 0, 0, l_cpus},
    {"where", 1, 1, l_where}, {"brief", 1, 1, l_brief},
    {"list", 1, 1, l_list}, {"flat", 1, 1, l_flat}, {"table", 1, 1, l_table},
    {"seed", 2, 2, l_seed}, {"rand", 1, 1, l_rand}, {"noise", 1, 4, l_noise}, {"call", 2, 2, l_call}, {NULL, 0, 0, NULL}};
