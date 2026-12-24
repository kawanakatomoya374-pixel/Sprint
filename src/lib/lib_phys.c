/* _phys: love.physics. The simulation is Box2D 2.3.2 (box2d.inc), the interface that of LÖVE 11: lengths are in pixels, `meter` of them to one
 * of Box2D's metres. Worlds, bodies, fixtures, shapes, joints and contacts are native objects with methods; several results come as an array.
 *
 * Who keeps what alive: a world's object marks the objects of everything in it, and each of those marks its world, so the whole of it lives
 * while any part can be reached. An object whose thing was destroyed has a NULL pointer, and using it is an error. */
#include "sp.h"
#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#define vm_set_error(...) ((void)(vm_set_error)(__VA_ARGS__), 1)      /* always 1: the compiler then sees that a failed check leaves */

typedef int32_t int32;
typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef int16_t int16;
typedef int8_t int8;
typedef float float32;

/* A failed assertion is remembered and reported when the call is over: Box2D itself returns early in the cases a program can cause. */
static const char *phys_failed;
#define b2Assert(x) do { if (!(x) && !phys_failed) phys_failed = #x; } while (0)
struct b2ContactManager;
struct b2Contact;
static void phys_contact_gone(struct b2ContactManager *m, struct b2Contact *c);
#define B2_CONTACT_GONE(m, c) phys_contact_gone(m, c)
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wfloat-equal"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wcast-align"
#pragma GCC diagnostic ignored "-Wswitch-default"
#pragma GCC diagnostic ignored "-Wstrict-aliasing"
#pragma GCC diagnostic ignored "-Wunknown-pragmas"
#endif
#include "box2d.inc"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

/* ---- objects ---------------------------------------------------------------------------------------------------------- */
enum { K_WORLD, K_BODY, K_FIXTURE, K_CONTACT, K_CIRCLE, K_POLYGON, K_EDGE, K_CHAIN, K_DISTANCE, K_FRICTION, K_GEAR, K_MOUSE, K_PRISMATIC, K_PULLEY,
       K_REVOLUTE, K_ROPE, K_WELD, K_WHEEL, K_MOTOR, K_COUNT };
static const NativeClass phys_cls[K_COUNT];
typedef struct {
    void *p;                /* the b2 thing; NULL once destroyed */
    SNativeObj *world;      /* the world's object; a shape taken from a fixture has the fixture's */
    SpValue user;
    int own;                /* a shape: 1 = made by the program and freed with this object */
} Thing;
typedef struct { b2Contact *c; SNativeObj *o; } CSlot;
typedef struct {
    Thing t;                /* p = the b2World */
    b2Body *ground;
    SpValue cb[5];          /* beginContact, endContact, preSolve, postSolve, the contact filter */
    b2ContactListener listener;
    b2ContactFilter filter;
    b2DestructionListener bye;
    VM *vm;
    int err;                /* a callback failed: the rest of the step runs without callbacks */
    int doomed;             /* destroy() was called inside a callback */
    CSlot *slot;            /* the objects of contacts, an open hash table */
    size_t nslot, used;
    SNativeObj **late;      /* what a callback destroyed: done after the step */
    size_t nlate, caplate;
} World;
static double meter = 30.0;
static inline float dn(double v) { return (float)v / (float)meter; }
static inline float up(float v) { return v * (float)meter; }
static inline float up2(float v) { return up(up(v)); }
static inline float dn2(double v) { return (float)v / (float)meter / (float)meter; }
static inline b2Vec2 vec(double x, double y) { b2Vec2 v; v.x = (float)x; v.y = (float)y; return v; }
static inline b2Vec2 dnv(double x, double y) { b2Vec2 v; v.x = dn(x); v.y = dn(y); return v; }
static int kind_of(SpValue v) {
    if (v.type != T_NATIVE) return -1;
    const uintptr_t d = (uintptr_t)AS_NATIVE(v)->cls - (uintptr_t)phys_cls;
    return d < sizeof(NativeClass) * K_COUNT ? (int)(d / sizeof(NativeClass)) : -1;
}
static World *world_of(SNativeObj *o) { return (World *)o->data; }
static Thing *thing(SpValue v) { return (Thing *)AS_NATIVE(v)->data; }
static const char *failed(void) { const char *f = phys_failed; phys_failed = NULL; return f; }
static int check(VM *vm) {      /* after a call that can fail inside Box2D */
    const char *f = failed();
    return f ? vm_set_error(vm, E_RUNTIME, "Box2D assertion failed: %s", f) : 0;
}

static SNativeObj *make(VM *vm, int kind, void *p, SNativeObj *world) {
    SNativeObj *o = vm_new_native_obj(vm, &phys_cls[kind], kind == K_WORLD ? sizeof(World) : sizeof(Thing));
    Thing *t = o->data;
    t->p = p;
    t->world = world;
    t->user = v_nil();
    return o;
}
static size_t ptr_hash(const void *p) { uintptr_t h = (uintptr_t)p >> 4; h *= (uintptr_t)0x9E3779B97F4A7C15u; return (size_t)(h ^ h >> 29); }
static CSlot *cslot(const World *w, const b2Contact *c) {
    if (!w->nslot) return NULL;
    for (size_t i = ptr_hash(c);; i++) {
        CSlot *s = &w->slot[i & (w->nslot - 1)];
        if (s->c == c) return s;
        if (!s->c) return NULL;
    }
}
static SNativeObj *contact_obj(World *w, SNativeObj *wo, b2Contact *c) {
    VM *vm = w->vm;
    CSlot *s = cslot(w, c);
    if (s) return s->o;
    if ((w->used + 1) * 2 > w->nslot) {
        const size_t n = w->nslot ? w->nslot * 2 : 64;
        CSlot *t = calloc(n, sizeof *t);
        if (!t) return NULL;
        for (size_t i = 0; i < w->nslot; i++)
            if (w->slot[i].c) {
                size_t k = ptr_hash(w->slot[i].c);
                while (t[k & (n - 1)].c) k++;
                t[k & (n - 1)] = w->slot[i];
            }
        free(w->slot);
        w->slot = t;
        w->nslot = n;
    }
    SNativeObj *o = make(vm, K_CONTACT, c, wo);
    size_t k = ptr_hash(c);
    while (w->slot[k & (w->nslot - 1)].c) k++;
    w->slot[k & (w->nslot - 1)] = (CSlot){c, o};
    w->used++;
    gc_wb(vm, &wo->h, v_obj(T_NATIVE, o));
    return o;
}
static void contact_forget(World *w, const b2Contact *c) {
    CSlot *s = cslot(w, c);
    if (!s) return;
    ((Thing *)s->o->data)->p = NULL;
    size_t i = (size_t)(s - w->slot), j = i;
    const size_t m = w->nslot - 1;
    for (;;) {      /* close the gap */
        w->slot[i].c = NULL;
        w->slot[i].o = NULL;
        for (;;) {
            j = (j + 1) & m;
            if (!w->slot[j].c) { w->used--; return; }
            const size_t h = ptr_hash(w->slot[j].c) & m;
            if (i <= j ? (i < h && h <= j) : (i < h || h <= j)) continue;
            break;
        }
        w->slot[i] = w->slot[j];
        i = j;
    }
}
/* the listener belongs to the world, which is how the world is found from the contact manager */
static World *listener_world(b2ContactListener *l) { return (World *)(void *)((char *)l - offsetof(World, listener)); }
static void phys_contact_gone(b2ContactManager *m, b2Contact *c) {
    if (m->m_contactListener && m->m_contactListener->vt != &b2ContactListener_vt) contact_forget(listener_world(m->m_contactListener), c);
}
static SpValue handle(void *user) { return user ? v_obj(T_NATIVE, (SNativeObj *)user) : v_nil(); }
static SNativeObj *world_obj(World *w) { return (SNativeObj *)w->t.user.as.o; }      /* `user` of a world holds itself */

/* ---- callbacks -------------------------------------------------------------------------------------------------------- */
static void contact_event(World *w, int which, b2Contact *c, const b2ContactImpulse *imp) {
    VM *vm = w->vm;
    if (w->cb[which].type == T_NIL || w->err) return;
    SpValue a[3 + 2 * b2_maxManifoldPoints], r = v_nil();
    int n = 3;
    SNativeObj *o = contact_obj(w, world_obj(w), c);
    if (!o) { w->err = vm_set_error(vm, E_RUNTIME, "out of memory"); return; }
    a[0] = handle(b2Fixture_GetUserData(b2Contact_GetFixtureA(c)));
    a[1] = handle(b2Fixture_GetUserData(b2Contact_GetFixtureB(c)));
    a[2] = v_obj(T_NATIVE, o);
    for (int i = 0; imp && i < imp->count; i++) { a[n++] = v_float((double)up(imp->normalImpulses[i])); a[n++] = v_float((double)up(imp->tangentImpulses[i])); }
    if (w->cb[which].type == T_FUNCTION && AS_FUNC(w->cb[which])->proto && !AS_FUNC(w->cb[which])->proto->has_rest && n > AS_FUNC(w->cb[which])->proto->nparams)
        n = AS_FUNC(w->cb[which])->proto->nparams;
    if (vm_call(vm, w->cb[which], n, a, &r)) w->err = 1;
}
static void on_begin(b2ContactListener *l, b2Contact *c) { contact_event(listener_world(l), 0, c, NULL); }
static void on_end(b2ContactListener *l, b2Contact *c) { World *w = listener_world(l); contact_event(w, 1, c, NULL); contact_forget(w, c); }
static void on_pre(b2ContactListener *l, b2Contact *c, b2Manifold *old) { (void)old; contact_event(listener_world(l), 2, c, NULL); }
static void on_post(b2ContactListener *l, b2Contact *c, b2ContactImpulse *imp) { contact_event(listener_world(l), 3, c, imp); }
static const b2ContactListener_VT listener_vt = {.BeginContact = on_begin, .EndContact = on_end, .PreSolve = on_pre, .PostSolve = on_post};

static bool may_collide(b2ContactFilter *f, b2Fixture *a, b2Fixture *b) {
    World *w = (World *)(void *)((char *)f - offsetof(World, filter));
    const b2Filter p = b2Fixture_GetFilterData(a), q = b2Fixture_GetFilterData(b);
    if (p.groupIndex != 0 && p.groupIndex == q.groupIndex) return p.groupIndex > 0;
    if ((p.maskBits & q.categoryBits) == 0 || (q.maskBits & p.categoryBits) == 0) return false;
    if (w->cb[4].type == T_NIL || w->err) return true;
    SpValue v[2] = {handle(b2Fixture_GetUserData(a)), handle(b2Fixture_GetUserData(b))}, r = v_nil();
    if (vm_call(w->vm, w->cb[4], 2, v, &r)) { w->err = 1; return true; }
    if (r.type == T_ARRAY) r = AS_ARRAY(r)->len ? array_get(AS_ARRAY(r), 0) : v_nil();
    return sp_truthy(r);
}
static const b2ContactFilter_VT filter_vt = {.ShouldCollide = may_collide};

static void gone(void *user) {
    if (!user) return;
    ((Thing *)((SNativeObj *)user)->data)->p = NULL;
}
static void bye_joint(b2DestructionListener *l, b2Joint *j) { (void)l; gone(b2Joint_GetUserData(j)); }
static void bye_fixture(b2DestructionListener *l, b2Fixture *f) { (void)l; gone(b2Fixture_GetUserData(f)); }
static const b2DestructionListener_VT bye_vt = {.SayGoodbye = bye_joint, .SayGoodbye_2 = bye_fixture};

static void thing_release(void *self) {
    Thing *t = self;
    if (t->own && t->p) { b2Shape *s = t->p; s->vt->dtor(s); free(s); t->p = NULL; }
}
static void world_release(void *self) {
    World *w = self;
    if (w->t.p) { b2World *b = w->t.p; b->m_contactManager.m_contactListener = NULL; b->m_destructionListener = NULL; b2World_dtor(b); free(b); w->t.p = NULL; }
    free(w->slot);
    free(w->late);
    w->slot = NULL;
    w->late = NULL;
}
static void thing_trace(VM *vm, SNativeObj *o) {
    Thing *t = o->data;
    gc_mark(vm, t->user);
    if (t->world) gc_mark(vm, v_obj(T_NATIVE, t->world));
}
static void world_trace(VM *vm, SNativeObj *o) {
    World *w = o->data;
    for (int i = 0; i < 5; i++) gc_mark(vm, w->cb[i]);
    if (!w->t.p) return;
    for (b2Body *b = b2World_GetBodyList(w->t.p); b; b = b2Body_GetNext(b)) {
        gc_mark(vm, handle(b2Body_GetUserData(b)));
        for (b2Fixture *f = b2Body_GetFixtureList(b); f; f = b2Fixture_GetNext(f)) gc_mark(vm, handle(b2Fixture_GetUserData(f)));
    }
    for (b2Joint *j = b2World_GetJointList(w->t.p); j; j = b2Joint_GetNext(j)) gc_mark(vm, handle(b2Joint_GetUserData(j)));
    for (size_t i = 0; i < w->nslot; i++) if (w->slot[i].c) gc_mark(vm, v_obj(T_NATIVE, w->slot[i].o));
}

/* ---- arguments and results -------------------------------------------------------------------------------------------- */
static const char *const kind_name[K_COUNT] = {"World", "Body", "Fixture", "Contact", "CircleShape", "PolygonShape", "EdgeShape", "ChainShape", "DistanceJoint",
    "FrictionJoint", "GearJoint", "MouseJoint", "PrismaticJoint", "PulleyJoint", "RevoluteJoint", "RopeJoint", "WeldJoint", "WheelJoint", "MotorJoint"};
static const char *what(SpValue v) {
    const int k = kind_of(v);
    return k >= 0 ? kind_name[k] : v.type == T_INT || v.type == T_FLOAT ? "number" : v.type == T_BOOL ? "boolean" : v.type == T_ARRAY ? "table" : type_name(v);
}
static void argerr_(VM *vm, int i, const char *want, SpValue v) { (void)vm_set_error(vm, E_TYPE, "bad argument #%d (%s expected, got %s)", i, want, v.type == T_NIL ? "no value" : what(v)); }
#define argerr(...) (argerr_(__VA_ARGS__), 1)
static int nums(VM *vm, int argc, const SpValue *argv, int from, int n, double *out) {
    for (int i = 0; i < n; i++) {
        const SpValue v = from + i < argc ? argv[from + i] : v_nil();
        if (v.type == T_FLOAT) out[i] = v.as.f;
        else if (v.type == T_INT) out[i] = (double)v.as.i;
        else return argerr(vm, from + i, "number", v);
    }
    return 0;
}
static int absent(int argc, const SpValue *argv, int i) { return i >= argc || argv[i].type == T_NIL; }
static int optnum(VM *vm, int argc, const SpValue *argv, int i, double def, double *out) {
    if (absent(argc, argv, i)) { *out = def; return 0; }
    return nums(vm, argc, argv, i, 1, out);
}
static int optbool(int argc, const SpValue *argv, int i, int def) { return absent(argc, argv, i) ? def : sp_truthy(argv[i]); }
static int floats(VM *vm, SpValue *ret, int n, const float *v) {
    SpValue a[2 * b2_maxPolygonVertices + 4];
    for (int i = 0; i < n; i++) a[i] = v_float((double)v[i]);
    *ret = v_obj(T_ARRAY, array_from(vm, a, n));
    return 0;
}
/* no result: for a Lua program really none, which print shows */
static int nothing(VM *vm, SpValue *ret) { return vm->lua ? floats(vm, ret, 0, NULL) : 0; }
static int pair(VM *vm, SpValue *ret, b2Vec2 v) { const float a[2] = {v.x, v.y}; return floats(vm, ret, 2, a); }
static int upair(VM *vm, SpValue *ret, b2Vec2 v) { const float a[2] = {up(v.x), up(v.y)}; return floats(vm, ret, 2, a); }
static int text(VM *vm, SpValue *ret, const char *s) { *ret = v_obj(T_STRING, vm_new_string(vm, s, strlen(s))); return 0; }
/* a list the caller fills: an array, or for a Lua program a table with the keys 1, 2, ... */
typedef struct { SpValue v; int64_t n; } List;
static void list_new(VM *vm, List *l, SpValue *ret) {
    l->n = 0;
    l->v = vm->lua ? v_obj(T_TABLE, vm_new_table(vm, 0)) : v_obj(T_ARRAY, vm_new_array(vm, 0));
    *ret = l->v;
}
static int list_add(VM *vm, List *l, SpValue v) {
    l->n++;
    return vm->lua ? table_set(vm, AS_TABLE(l->v), v_int(l->n), v) : array_push(vm, AS_ARRAY(l->v), v);
}
static int want(VM *vm, int argc, const SpValue *argv, int i, int kind, Thing **out) {
    const SpValue v = i < argc ? argv[i] : v_nil();
    const int k = kind_of(v);
    if (k != kind) return argerr(vm, i, kind_name[kind], v);
    *out = thing(v);
    if (!(*out)->p) return vm_set_error(vm, E_RUNTIME, "Attempt to use destroyed %s.", kind == K_BODY ? "body" : kind == K_FIXTURE ? "fixture" : kind == K_WORLD ? "world" : "contact");
    return 0;
}
static int want_joint(VM *vm, int argc, const SpValue *argv, int i, Thing **out) {
    const SpValue v = i < argc ? argv[i] : v_nil();
    if (kind_of(v) < K_DISTANCE) return argerr(vm, i, "Joint", v);
    *out = thing(v);
    return (*out)->p ? 0 : vm_set_error(vm, E_RUNTIME, "Attempt to use destroyed joint.");
}
static int want_shape(VM *vm, int argc, const SpValue *argv, int i, Thing **out) {
    const SpValue v = i < argc ? argv[i] : v_nil();
    const int k = kind_of(v);
    if (k < K_CIRCLE || k > K_CHAIN) return argerr(vm, i, "Shape", v);
    Thing *t = thing(v);
    if (!t->p || (!t->own && !((Thing *)t->world->data)->p)) return vm_set_error(vm, E_RUNTIME, "Attempt to use a shape of a destroyed fixture.");
    *out = t;
    return 0;
}
/* the coordinates of a list given one by one or as one table / array; the caller frees *out */
static int coords(VM *vm, int argc, const SpValue *argv, int from, double **out, int *n) {
    const SpValue v = from < argc ? argv[from] : v_nil();
    int64_t len = argc - from;
    if (v.type == T_ARRAY) len = AS_ARRAY(v)->len;
    else if (v.type == T_TABLE) len = lua_table_len(AS_TABLE(v));
    if (len < 0) len = 0;
    if (len > 1 << 24) return vm_set_error(vm, E_VALUE, "too many coordinates");
    double *d = malloc((size_t)(len ? len : 1) * sizeof *d);
    if (!d) return vm_set_error(vm, E_RUNTIME, "out of memory");
    for (int64_t i = 0; i < len; i++) {
        SpValue e = v_nil();
        if (v.type == T_ARRAY) e = array_get(AS_ARRAY(v), i);
        else if (v.type == T_TABLE) { int found; if (table_get(vm, AS_TABLE(v), v_int(i + 1), &e, &found)) { free(d); return 1; } }
        else e = argv[from + i];
        if (e.type == T_INT) d[i] = (double)e.as.i;
        else if (e.type == T_FLOAT) d[i] = e.as.f;
        else { free(d); return argerr(vm, from, "number", e); }
    }
    *out = d;
    *n = (int)len;
    return 0;
}

/* In the tables of methods a greatest argument count of -2 says: any number, and it may call back into the program (a collision callback),
 * so compiled code leaves the call to the interpreter. */
/* ---- common methods --------------------------------------------------------------------------------------------------- */
#define FN(name) static int name(VM *vm, int argc, SpValue *argv, SpValue *ret)
#define UNUSED (void)vm; (void)argc; (void)argv; (void)ret
static int receiver(VM *vm, int argc, const SpValue *argv) { return argc >= 1 && kind_of(argv[0]) >= 0 ? 0 : argerr(vm, 0, "Object", argc ? argv[0] : v_nil()); }
FN(o_type) { UNUSED; if (receiver(vm, argc, argv)) return 1; return text(vm, ret, kind_name[kind_of(argv[0])]); }
FN(o_typeof) {
    UNUSED;
    if (receiver(vm, argc, argv)) return 1;
    const int k = kind_of(argv[0]);
    if (argc < 2 || argv[1].type != T_STRING) return argerr(vm, 1, "string", argc < 2 ? v_nil() : argv[1]);
    const char *s = AS_STR(argv[1])->dp;
    *ret = v_bool(!strcmp(s, kind_name[k]) || !strcmp(s, "Object") || (k >= K_CIRCLE && k <= K_CHAIN && !strcmp(s, "Shape")) || (k >= K_DISTANCE && !strcmp(s, "Joint")));
    return 0;
}
FN(o_release) { UNUSED; *ret = v_bool(1); return 0; }
FN(o_destroyed) { UNUSED; if (receiver(vm, argc, argv)) return 1; *ret = v_bool(thing(argv[0])->p == NULL); return 0; }
FN(o_getuser) { UNUSED; if (receiver(vm, argc, argv)) return 1; *ret = thing(argv[0])->user; return 0; }
FN(o_setuser) {
    UNUSED;
    if (receiver(vm, argc, argv)) return 1;
    const SpValue v = argc > 1 ? argv[1] : v_nil();
    gc_wb(vm, &AS_NATIVE(argv[0])->h, v);
    thing(argv[0])->user = v;
    return 0;
}
#define COMMON {"type", 1, -1, o_type}, {"typeOf", 1, -1, o_typeof}, {"release", 1, -1, o_release}
#define USERDATA {"getUserData", 1, -1, o_getuser}, {"setUserData", 1, -1, o_setuser}, {"isDestroyed", 1, -1, o_destroyed}

/* methods made from one expression: `s` is the b2 thing, a[] the numbers given */
#define SELF(T, kind) Thing *t_; if (want(vm, argc, argv, 0, kind, &t_)) return 1; T *s = t_->p; (void)s
#define GETF(name, T, kind, expr) FN(name) { UNUSED; SELF(T, kind); *ret = v_float((double)(expr)); return 0; }
#define GETI(name, T, kind, expr) FN(name) { UNUSED; SELF(T, kind); *ret = v_int((int64_t)(expr)); return 0; }
#define GETB(name, T, kind, expr) FN(name) { UNUSED; SELF(T, kind); *ret = v_bool(expr); return 0; }
#define GETU(name, T, kind, expr) FN(name) { UNUSED; SELF(T, kind); return upair(vm, ret, expr); }
#define SETN(name, T, kind, n, stmt) FN(name) { UNUSED; double a[n]; SELF(T, kind); if (nums(vm, argc, argv, 1, n, a)) return 1; stmt; return phys_failed ? check(vm) : 0; }
#define SETB(name, T, kind, stmt) FN(name) { UNUSED; SELF(T, kind); if (argc < 2 || argv[1].type != T_BOOL) return argerr(vm, 1, "boolean", argc < 2 ? v_nil() : argv[1]); const bool on = argv[1].as.b; stmt; return phys_failed ? check(vm) : 0; }

/* ---- bodies ----------------------------------------------------------------------------------------------------------- */
#define BG(name, how, expr) how(name, b2Body, K_BODY, expr)
BG(b_x, GETF, up(b2Body_GetPosition(s).x))
BG(b_y, GETF, up(b2Body_GetPosition(s).y))
BG(b_angle, GETF, b2Body_GetAngle(s))
BG(b_position, GETU, b2Body_GetPosition(s))
BG(b_velocity, GETU, b2Body_GetLinearVelocity(s))
BG(b_wcenter, GETU, b2Body_GetWorldCenter(s))
BG(b_lcenter, GETU, b2Body_GetLocalCenter(s))
BG(b_avel, GETF, b2Body_GetAngularVelocity(s))
BG(b_mass, GETF, b2Body_GetMass(s))
BG(b_inertia, GETF, up2(b2Body_GetInertia(s)))
BG(b_adamp, GETF, b2Body_GetAngularDamping(s))
BG(b_ldamp, GETF, b2Body_GetLinearDamping(s))
BG(b_gscale, GETF, b2Body_GetGravityScale(s))
BG(b_bullet, GETB, b2Body_IsBullet(s))
BG(b_active, GETB, b2Body_IsActive(s))
BG(b_awake, GETB, b2Body_IsAwake(s))
BG(b_sleepok, GETB, b2Body_IsSleepingAllowed(s))
BG(b_fixed, GETB, b2Body_IsFixedRotation(s))
#define BS(name, n, stmt) SETN(name, b2Body, K_BODY, n, stmt)
BS(b_setx, 1, b2Body_SetTransform(s, dnv(a[0], (double)up(b2Body_GetPosition(s).y)), b2Body_GetAngle(s)))
BS(b_sety, 1, b2Body_SetTransform(s, dnv((double)up(b2Body_GetPosition(s).x), a[0]), b2Body_GetAngle(s)))
BS(b_setpos, 2, b2Body_SetTransform(s, dnv(a[0], a[1]), b2Body_GetAngle(s)))
BS(b_setangle, 1, b2Body_SetTransform(s, b2Body_GetPosition(s), (float)a[0]))
BS(b_setvel, 2, b2Body_SetLinearVelocity(s, dnv(a[0], a[1])))
BS(b_setavel, 1, b2Body_SetAngularVelocity(s, (float)a[0]))
BS(b_setadamp, 1, b2Body_SetAngularDamping(s, (float)a[0]))
BS(b_setldamp, 1, b2Body_SetLinearDamping(s, (float)a[0]))
BS(b_setgscale, 1, b2Body_SetGravityScale(s, (float)a[0]))
SETB(b_setbullet, b2Body, K_BODY, b2Body_SetBullet(s, on))
SETB(b_setactive, b2Body, K_BODY, b2Body_SetActive(s, on))
SETB(b_setawake, b2Body, K_BODY, b2Body_SetAwake(s, on))
SETB(b_setsleepok, b2Body, K_BODY, b2Body_SetSleepingAllowed(s, on))
SETB(b_setfixed, b2Body, K_BODY, b2Body_SetFixedRotation(s, on))
FN(b_transform) { UNUSED; SELF(b2Body, K_BODY); const b2Vec2 p = b2Body_GetPosition(s); const float a[3] = {up(p.x), up(p.y), b2Body_GetAngle(s)}; return floats(vm, ret, 3, a); }
BS(b_settransform, 3, b2Body_SetTransform(s, dnv(a[0], a[1]), (float)a[2]))
FN(b_massdata) {
    UNUSED; SELF(b2Body, K_BODY);
    b2MassData d;
    b2Body_GetMassData(s, &d);
    const float a[4] = {up(d.center.x), up(d.center.y), d.mass, up2(d.I)};
    return floats(vm, ret, 4, a);
}
FN(b_setmassdata) {
    UNUSED; double a[4]; SELF(b2Body, K_BODY);
    if (nums(vm, argc, argv, 1, 4, a)) return 1;
    b2MassData d;
    d.center = dnv(a[0], a[1]);
    d.mass = (float)a[2];
    d.I = dn2(a[3]);
    b2Body_SetMassData(s, &d);
    return check(vm);
}
FN(b_setmass) {
    UNUSED; double a[1]; SELF(b2Body, K_BODY);
    if (nums(vm, argc, argv, 1, 1, a)) return 1;
    b2MassData d;
    b2Body_GetMassData(s, &d);
    d.mass = (float)a[0];
    b2Body_SetMassData(s, &d);
    return check(vm);
}
FN(b_setinertia) {
    UNUSED; double a[1]; SELF(b2Body, K_BODY);
    if (nums(vm, argc, argv, 1, 1, a)) return 1;
    b2MassData d;
    d.center = b2Body_GetLocalCenter(s);
    d.mass = b2Body_GetMass(s);
    d.I = dn2(a[0]);
    b2Body_SetMassData(s, &d);
    return check(vm);
}
FN(b_resetmass) { UNUSED; SELF(b2Body, K_BODY); b2Body_ResetMassData(s); return check(vm); }
static const char *const body_types[3] = {"static", "kinematic", "dynamic"};
static int body_type(VM *vm, SpValue v, int32 *out) {
    for (int i = 0; v.type == T_STRING && i < 3; i++) if (!strcmp(AS_STR(v)->dp, body_types[i])) { *out = i; return 0; }
    return vm_set_error(vm, E_VALUE, "Invalid Body type '%.40s', expected one of: 'static', 'dynamic', 'kinematic'", v.type == T_STRING ? AS_STR(v)->dp : type_name(v));
}
FN(b_type) { UNUSED; SELF(b2Body, K_BODY); return text(vm, ret, body_types[b2Body_GetType(s)]); }
FN(b_settype) {
    UNUSED; SELF(b2Body, K_BODY);
    int32 k;
    if (body_type(vm, argc > 1 ? argv[1] : v_nil(), &k)) return 1;
    b2Body_SetType(s, k);
    return check(vm);
}
/* force(fx, fy[, x, y][, wake]) */
static int push(VM *vm, int argc, SpValue *argv, int impulse) {
    double a[4]; SELF(b2Body, K_BODY);
    if (nums(vm, argc, argv, 1, 2, a)) return 1;
    int at = 0, wake = 1;
    if (argc >= 5) { if (nums(vm, argc, argv, 3, 2, a + 2)) return 1; at = 1; wake = optbool(argc, argv, 5, 1); }
    else if (argc == 4) wake = optbool(argc, argv, 3, 1);
    else if (argc != 3) return vm_set_error(vm, E_TYPE, "Wrong number of parameters.");
    const b2Vec2 f = dnv(a[0], a[1]);
    if (impulse) b2Body_ApplyLinearImpulse(s, f, at ? dnv(a[2], a[3]) : b2Body_GetWorldCenter(s), wake);
    else if (at) b2Body_ApplyForce(s, f, dnv(a[2], a[3]), wake);
    else b2Body_ApplyForceToCenter(s, f, wake);
    return 0;
}
FN(b_force) { UNUSED; return push(vm, argc, argv, 0); }
FN(b_impulse) { UNUSED; return push(vm, argc, argv, 1); }
BS(b_torque, 1, b2Body_ApplyTorque(s, dn2(a[0]), optbool(argc, argv, 2, 1)))
BS(b_aimpulse, 1, b2Body_ApplyAngularImpulse(s, dn2(a[0]), optbool(argc, argv, 2, 1)))
#define BMAP(name, f) FN(name) { UNUSED; double a[2]; SELF(b2Body, K_BODY); if (nums(vm, argc, argv, 1, 2, a)) return 1; return upair(vm, ret, f(s, dnv(a[0], a[1]))); }
BMAP(b_wpoint, b2Body_GetWorldPoint)
BMAP(b_wvector, b2Body_GetWorldVector)
BMAP(b_lpoint, b2Body_GetLocalPoint)
BMAP(b_lvector, b2Body_GetLocalVector)
BMAP(b_velw, b2Body_GetLinearVelocityFromWorldPoint)
BMAP(b_vell, b2Body_GetLinearVelocityFromLocalPoint)
static int mapped(VM *vm, int argc, SpValue *argv, SpValue *ret, b2Vec2 (*f)(b2Body *, b2Vec2)) {
    SELF(b2Body, K_BODY);
    double *d;
    int n;
    if (coords(vm, argc, argv, 1, &d, &n)) return 1;
    SArray *r = vm_new_array(vm, n);
    *ret = v_obj(T_ARRAY, r);
    int rc = 0;
    for (int i = 0; i + 1 < n && !rc; i += 2) {
        const b2Vec2 v = f(s, dnv(d[i], d[i + 1]));
        rc = array_push(vm, r, v_float((double)up(v.x))) || array_push(vm, r, v_float((double)up(v.y)));
    }
    free(d);
    return rc;
}
FN(b_wpoints) { return mapped(vm, argc, argv, ret, b2Body_GetWorldPoint); }
FN(b_lpoints) { return mapped(vm, argc, argv, ret, b2Body_GetLocalPoint); }
FN(b_world) { UNUSED; SELF(b2Body, K_BODY); *ret = v_obj(T_NATIVE, t_->world); return 0; }
FN(b_fixtures) {
    UNUSED; SELF(b2Body, K_BODY);
    List l;
    list_new(vm, &l, ret);
    for (b2Fixture *f = b2Body_GetFixtureList(s); f; f = b2Fixture_GetNext(f)) if (list_add(vm, &l, handle(b2Fixture_GetUserData(f)))) return 1;
    return 0;
}
FN(b_joints) {
    UNUSED; SELF(b2Body, K_BODY);
    List l;
    list_new(vm, &l, ret);
    for (b2JointEdge *e = b2Body_GetJointList(s); e; e = e->next) if (list_add(vm, &l, handle(b2Joint_GetUserData(e->joint)))) return 1;
    return 0;
}
FN(b_contacts) {
    UNUSED; SELF(b2Body, K_BODY);
    List l;
    list_new(vm, &l, ret);
    for (b2ContactEdge *e = b2Body_GetContactList(s); e; e = e->next) {
        SNativeObj *o = contact_obj(world_of(t_->world), t_->world, e->contact);
        if (!o || list_add(vm, &l, v_obj(T_NATIVE, o))) return 1;
    }
    return 0;
}
FN(b_touching) {
    UNUSED; SELF(b2Body, K_BODY);
    Thing *o;
    if (want(vm, argc, argv, 1, K_BODY, &o)) return 1;
    *ret = v_bool(0);
    for (b2ContactEdge *e = b2Body_GetContactList(s); e; e = e->next) if (e->other == o->p && b2Contact_IsTouching(e->contact)) { *ret = v_bool(1); break; }
    return 0;
}
static int later(World *w, SpValue v) {      /* the world is in a step: destroy it afterwards */
    if (w->nlate == w->caplate) {
        const size_t c = w->caplate ? w->caplate * 2 : 16;
        SNativeObj **n = realloc(w->late, c * sizeof *n);
        if (!n) return vm_set_error(w->vm, E_RUNTIME, "out of memory");
        w->late = n;
        w->caplate = c;
    }
    w->late[w->nlate++] = AS_NATIVE(v);
    return 0;
}
/* destroy a body, a fixture or a joint */
static void destroy(World *w, SNativeObj *o) {
    Thing *t = o->data;
    const int k = kind_of(v_obj(T_NATIVE, o));
    if (!t->p) return;
    if (k == K_BODY) b2World_DestroyBody(w->t.p, t->p);
    else if (k == K_FIXTURE) b2Body_DestroyFixture(b2Fixture_GetBody(t->p), t->p);
    else b2World_DestroyJoint(w->t.p, t->p);
    t->p = NULL;
}
static int step_error(VM *vm, World *w) {
    if (w->err) { w->err = 0; phys_failed = NULL; return 1; }
    return check(vm);
}
FN(o_destroy) {
    UNUSED;
    if (receiver(vm, argc, argv)) return 1;
    Thing *t = thing(argv[0]);
    if (kind_of(argv[0]) != K_BODY && kind_of(argv[0]) != K_FIXTURE && kind_of(argv[0]) < K_DISTANCE) return argerr(vm, 0, "Body", argv[0]);
    if (!t->p) return vm_set_error(vm, E_RUNTIME, "Attempt to use destroyed %s.", kind_of(argv[0]) == K_BODY ? "body" : kind_of(argv[0]) == K_FIXTURE ? "fixture" : "joint");
    World *w = world_of(t->world);
    if (b2World_IsLocked(w->t.p)) return later(w, argv[0]);
    destroy(w, AS_NATIVE(argv[0]));
    return step_error(vm, w);
}
static const NativeDesc body_methods[] = {COMMON, USERDATA, {"destroy", 1, -2, o_destroy},
    {"getX", 1, -1, b_x}, {"getY", 1, -1, b_y}, {"getAngle", 1, -1, b_angle}, {"getPosition", 1, -1, b_position}, {"getTransform", 1, -1, b_transform},
    {"getLinearVelocity", 1, -1, b_velocity}, {"getWorldCenter", 1, -1, b_wcenter}, {"getLocalCenter", 1, -1, b_lcenter}, {"getAngularVelocity", 1, -1, b_avel},
    {"getMass", 1, -1, b_mass}, {"getInertia", 1, -1, b_inertia}, {"getMassData", 1, -1, b_massdata}, {"getAngularDamping", 1, -1, b_adamp}, {"getLinearDamping", 1, -1, b_ldamp},
    {"getGravityScale", 1, -1, b_gscale}, {"getType", 1, -1, b_type}, {"applyLinearImpulse", 1, -1, b_impulse}, {"applyAngularImpulse", 1, -1, b_aimpulse},
    {"applyTorque", 1, -1, b_torque}, {"applyForce", 1, -1, b_force}, {"setX", 1, -1, b_setx}, {"setY", 1, -1, b_sety}, {"setLinearVelocity", 1, -1, b_setvel},
    {"setAngle", 1, -1, b_setangle}, {"setAngularVelocity", 1, -1, b_setavel}, {"setPosition", 1, -1, b_setpos}, {"setTransform", 1, -1, b_settransform},
    {"resetMassData", 1, -1, b_resetmass}, {"setMassData", 1, -1, b_setmassdata}, {"setMass", 1, -1, b_setmass}, {"setInertia", 1, -1, b_setinertia},
    {"setAngularDamping", 1, -1, b_setadamp}, {"setLinearDamping", 1, -1, b_setldamp}, {"setGravityScale", 1, -1, b_setgscale}, {"setType", 1, -2, b_settype},
    {"getWorldPoint", 1, -1, b_wpoint}, {"getWorldVector", 1, -1, b_wvector}, {"getWorldPoints", 1, -1, b_wpoints}, {"getLocalPoint", 1, -1, b_lpoint},
    {"getLocalVector", 1, -1, b_lvector}, {"getLocalPoints", 1, -1, b_lpoints}, {"getLinearVelocityFromWorldPoint", 1, -1, b_velw}, {"getLinearVelocityFromLocalPoint", 1, -1, b_vell},
    {"isBullet", 1, -1, b_bullet}, {"setBullet", 1, -1, b_setbullet}, {"isActive", 1, -1, b_active}, {"isAwake", 1, -1, b_awake}, {"setSleepingAllowed", 1, -1, b_setsleepok},
    {"isSleepingAllowed", 1, -1, b_sleepok}, {"setActive", 1, -2, b_setactive}, {"setAwake", 1, -1, b_setawake}, {"setFixedRotation", 1, -1, b_setfixed},
    {"isFixedRotation", 1, -1, b_fixed}, {"isTouching", 1, -1, b_touching}, {"getWorld", 1, -1, b_world}, {"getFixtures", 1, -1, b_fixtures}, {"getJoints", 1, -1, b_joints},
    {"getContacts", 1, -1, b_contacts}, {"getFixtureList", 1, -1, b_fixtures}, {"getJointList", 1, -1, b_joints}, {"getContactList", 1, -1, b_contacts}, {NULL, 0, 0, NULL}};

/* ---- shapes ----------------------------------------------------------------------------------------------------------- */
#define SHAPE(T) Thing *t_; if (want_shape(vm, argc, argv, 0, &t_)) return 1; T *s = t_->p; (void)s
static const char *const shape_types[4] = {"circle", "edge", "polygon", "chain"};
static b2Transform placed(double x, double y, double r) { b2Transform t; t.p = dnv(x, y); b2Rot_Set(&t.q, (float)r); return t; }
FN(s_type) { UNUSED; SHAPE(b2Shape); return text(vm, ret, shape_types[b2Shape_GetType(s)]); }
FN(s_radius) { UNUSED; SHAPE(b2Shape); *ret = v_float((double)up(s->m_radius)); return 0; }
FN(s_children) { UNUSED; SHAPE(b2Shape); *ret = v_int(s->vt->GetChildCount(s)); return 0; }
FN(s_test) { UNUSED; SHAPE(b2Shape); double a[5]; if (nums(vm, argc, argv, 1, 5, a)) return 1; *ret = v_bool(s->vt->TestPoint(s, placed(a[0], a[1], a[2]), dnv(a[3], a[4]))); return 0; }
static int child_index(VM *vm, int argc, SpValue *argv, int i, b2Shape *s, int32 *out) {
    double c;
    if (optnum(vm, argc, argv, i, 1, &c)) return 1;
    if (!(c >= 1 && c <= s->vt->GetChildCount(s))) return vm_set_error(vm, E_VALUE, "Physics error: index out of bounds");
    *out = (int32)c - 1;
    return 0;
}
FN(s_ray) {
    UNUSED; SHAPE(b2Shape);
    double a[8];
    int32 ci;
    if (nums(vm, argc, argv, 1, 8, a) || child_index(vm, argc, argv, 9, s, &ci)) return 1;
    b2RayCastInput in;
    b2RayCastOutput o;
    in.p1 = dnv(a[0], a[1]);
    in.p2 = dnv(a[2], a[3]);
    in.maxFraction = (float)a[4];
    if (!s->vt->RayCast(s, &o, in, placed(a[5], a[6], a[7]), ci)) return nothing(vm, ret);
    const float r[3] = {o.normal.x, o.normal.y, o.fraction};
    return floats(vm, ret, 3, r);
}
static int box(VM *vm, SpValue *ret, b2AABB b) { const float r[4] = {up(b.lowerBound.x), up(b.lowerBound.y), up(b.upperBound.x), up(b.upperBound.y)}; return floats(vm, ret, 4, r); }
FN(s_aabb) {
    UNUSED; SHAPE(b2Shape);
    double a[3];
    int32 ci;
    b2AABB b;
    if (nums(vm, argc, argv, 1, 3, a) || child_index(vm, argc, argv, 4, s, &ci)) return 1;
    s->vt->ComputeAABB(s, &b, placed(a[0], a[1], a[2]), ci);
    return box(vm, ret, b);
}
static int massdata(VM *vm, SpValue *ret, const b2MassData *d) { const float r[4] = {up(d->center.x), up(d->center.y), d->mass, up2(d->I)}; return floats(vm, ret, 4, r); }
FN(s_mass) {
    UNUSED; SHAPE(b2Shape);
    double a[1];
    b2MassData d;
    if (nums(vm, argc, argv, 1, 1, a)) return 1;
    s->vt->ComputeMass(s, &d, (float)a[0]);
    return check(vm) || massdata(vm, ret, &d);
}
FN(sc_point) { UNUSED; SHAPE(b2CircleShape); return upair(vm, ret, s->m_p); }
FN(sc_setpoint) { UNUSED; SHAPE(b2CircleShape); double a[2]; if (nums(vm, argc, argv, 1, 2, a)) return 1; s->m_p = dnv(a[0], a[1]); return 0; }
FN(sc_setradius) { UNUSED; SHAPE(b2CircleShape); double a[1]; if (nums(vm, argc, argv, 1, 1, a)) return 1; s->base.m_radius = dn(a[0]); return 0; }
FN(sp_points) {
    UNUSED; SHAPE(b2PolygonShape);
    float r[2 * b2_maxPolygonVertices];
    const int n = b2PolygonShape_GetVertexCount(s);
    for (int i = 0; i < n; i++) { const b2Vec2 v = b2PolygonShape_GetVertex(s, i); r[2 * i] = up(v.x); r[2 * i + 1] = up(v.y); }
    return floats(vm, ret, 2 * n, r);
}
FN(sp_validate) { UNUSED; SHAPE(b2PolygonShape); *ret = v_bool(b2PolygonShape_Validate(s)); return 0; }
FN(se_points) { UNUSED; SHAPE(b2EdgeShape); const float r[4] = {up(s->m_vertex1.x), up(s->m_vertex1.y), up(s->m_vertex2.x), up(s->m_vertex2.y)}; return floats(vm, ret, 4, r); }
/* the neighbours of an edge or a chain: next and previous, shared by both kinds of shape */
static void neighbour(b2Shape *s, int next, b2Vec2 **v, bool **has) {
    if (b2Shape_GetType(s) == b2Shape_e_edge) { b2EdgeShape *e = (b2EdgeShape *)s; *v = next ? &e->m_vertex3 : &e->m_vertex0; *has = next ? &e->m_hasVertex3 : &e->m_hasVertex0; }
    else { b2ChainShape *c = (b2ChainShape *)s; *v = next ? &c->m_nextVertex : &c->m_prevVertex; *has = next ? &c->m_hasNextVertex : &c->m_hasPrevVertex; }
}
static int near_get(VM *vm, int argc, SpValue *argv, SpValue *ret, int next) {
    SHAPE(b2Shape);
    b2Vec2 *v;
    bool *has;
    neighbour(s, next, &v, &has);
    return *has ? upair(vm, ret, *v) : nothing(vm, ret);
}
static int near_set(VM *vm, int argc, SpValue *argv, int next) {
    SHAPE(b2Shape);
    b2Vec2 *v;
    bool *has;
    double a[2];
    neighbour(s, next, &v, &has);
    if (absent(argc, argv, 1)) { *has = false; return 0; }
    if (nums(vm, argc, argv, 1, 2, a)) return 1;
    *v = dnv(a[0], a[1]);
    *has = true;
    return 0;
}
FN(sn_next) { return near_get(vm, argc, argv, ret, 1); }
FN(sn_prev) { return near_get(vm, argc, argv, ret, 0); }
FN(sn_setnext) { UNUSED; return near_set(vm, argc, argv, 1); }
FN(sn_setprev) { UNUSED; return near_set(vm, argc, argv, 0); }
FN(sh_count) { UNUSED; SHAPE(b2ChainShape); *ret = v_int(s->m_count); return 0; }
FN(sh_point) {
    UNUSED; SHAPE(b2ChainShape);
    double a[1];
    if (nums(vm, argc, argv, 1, 1, a)) return 1;
    if (!(a[0] >= 1 && a[0] <= s->m_count)) return vm_set_error(vm, E_VALUE, "Physics error: index out of bounds");
    return upair(vm, ret, s->m_vertices[(int)a[0] - 1]);
}
FN(sh_points) {
    UNUSED; SHAPE(b2ChainShape);
    SArray *r = vm_new_array(vm, 2 * s->m_count);
    *ret = v_obj(T_ARRAY, r);
    for (int i = 0; i < s->m_count; i++)
        if (array_push(vm, r, v_float((double)up(s->m_vertices[i].x))) || array_push(vm, r, v_float((double)up(s->m_vertices[i].y)))) return 1;
    return 0;
}
static int new_shape(VM *vm, int kind, b2Shape *s, SpValue *ret) {      /* s: malloc'ed and built */
    const char *f = failed();
    if (f) { s->vt->dtor(s); free(s); return vm_set_error(vm, E_RUNTIME, "Box2D assertion failed: %s", f); }
    SNativeObj *o = make(vm, kind, s, NULL);
    ((Thing *)o->data)->own = 1;
    *ret = v_obj(T_NATIVE, o);
    return 0;
}
static void *room(size_t n) { void *p = calloc(1, n); if (!p) abort(); return p; }
FN(sh_edge) {
    UNUSED; SHAPE(b2ChainShape);
    int32 ci;
    if (child_index(vm, argc, argv, 1, &s->base, &ci)) return 1;
    b2EdgeShape *e = b2EdgeShape_ctor(room(sizeof *e));
    b2ChainShape_GetChildEdge(s, e, ci);
    return new_shape(vm, K_EDGE, &e->base, ret);
}
#define SHAPES COMMON, {"getType", 1, -1, s_type}, {"getRadius", 1, -1, s_radius}, {"getChildCount", 1, -1, s_children}, {"testPoint", 1, -1, s_test}, {"rayCast", 1, -1, s_ray}, \
    {"computeAABB", 1, -1, s_aabb}, {"computeMass", 1, -1, s_mass}
#define NEAR {"getNextVertex", 1, -1, sn_next}, {"getPreviousVertex", 1, -1, sn_prev}, {"setNextVertex", 1, -1, sn_setnext}, {"setPreviousVertex", 1, -1, sn_setprev}
static const NativeDesc circle_methods[] = {SHAPES, {"setRadius", 1, -1, sc_setradius}, {"getPoint", 1, -1, sc_point}, {"setPoint", 1, -1, sc_setpoint}, {NULL, 0, 0, NULL}};
static const NativeDesc polygon_methods[] = {SHAPES, {"getPoints", 1, -1, sp_points}, {"validate", 1, -1, sp_validate}, {NULL, 0, 0, NULL}};
static const NativeDesc edge_methods[] = {SHAPES, NEAR, {"getPoints", 1, -1, se_points}, {NULL, 0, 0, NULL}};
static const NativeDesc chain_methods[] = {SHAPES, NEAR, {"getChildEdge", 1, -1, sh_edge}, {"getVertexCount", 1, -1, sh_count}, {"getPoint", 1, -1, sh_point}, {"getPoints", 1, -1, sh_points}, {NULL, 0, 0, NULL}};

/* ---- fixtures --------------------------------------------------------------------------------------------------------- */
#define FG(name, how, expr) how(name, b2Fixture, K_FIXTURE, expr)
#define FS(name, stmt) SETN(name, b2Fixture, K_FIXTURE, 1, stmt)
FN(f_type) { UNUSED; SELF(b2Fixture, K_FIXTURE); return text(vm, ret, shape_types[b2Fixture_GetType(s)]); }
FG(f_friction, GETF, b2Fixture_GetFriction(s))
FG(f_restitution, GETF, b2Fixture_GetRestitution(s))
FG(f_density, GETF, b2Fixture_GetDensity(s))
FG(f_sensor, GETB, b2Fixture_IsSensor(s))
FS(f_setfriction, b2Fixture_SetFriction(s, (float)a[0]))
FS(f_setrestitution, b2Fixture_SetRestitution(s, (float)a[0]))
FS(f_setdensity, b2Fixture_SetDensity(s, (float)a[0]))
SETB(f_setsensor, b2Fixture, K_FIXTURE, b2Fixture_SetSensor(s, on))
FN(f_body) { UNUSED; SELF(b2Fixture, K_FIXTURE); *ret = handle(b2Body_GetUserData(b2Fixture_GetBody(s))); return 0; }
FN(f_shape) {
    UNUSED; SELF(b2Fixture, K_FIXTURE);
    static const int kinds[4] = {K_CIRCLE, K_EDGE, K_POLYGON, K_CHAIN};
    *ret = v_obj(T_NATIVE, make(vm, kinds[b2Fixture_GetType(s)], b2Fixture_GetShape(s), AS_NATIVE(argv[0])));
    return 0;
}
FN(f_test) { UNUSED; SELF(b2Fixture, K_FIXTURE); double a[2]; if (nums(vm, argc, argv, 1, 2, a)) return 1; *ret = v_bool(b2Fixture_TestPoint(s, dnv(a[0], a[1]))); return 0; }
FN(f_ray) {
    UNUSED; SELF(b2Fixture, K_FIXTURE);
    double a[5];
    int32 ci;
    if (nums(vm, argc, argv, 1, 5, a) || child_index(vm, argc, argv, 6, b2Fixture_GetShape(s), &ci)) return 1;
    b2RayCastInput in;
    b2RayCastOutput o;
    in.p1 = dnv(a[0], a[1]);
    in.p2 = dnv(a[2], a[3]);
    in.maxFraction = (float)a[4];
    if (!b2Fixture_RayCast(s, &o, in, ci)) return nothing(vm, ret);
    const float r[3] = {o.normal.x, o.normal.y, o.fraction};
    return floats(vm, ret, 3, r);
}
FN(f_filter) { UNUSED; SELF(b2Fixture, K_FIXTURE); const b2Filter f = b2Fixture_GetFilterData(s); const SpValue r[3] = {v_int(f.categoryBits), v_int(f.maskBits), v_int(f.groupIndex)}; *ret = v_obj(T_ARRAY, array_from(vm, r, 3)); return 0; }
FN(f_setfilter) {
    UNUSED; SELF(b2Fixture, K_FIXTURE);
    double a[3];
    if (nums(vm, argc, argv, 1, 3, a)) return 1;
    b2Filter f;
    f.categoryBits = (uint16)(int64_t)a[0];
    f.maskBits = (uint16)(int64_t)a[1];
    f.groupIndex = (int16)(int64_t)a[2];
    b2Fixture_SetFilterData(s, f);
    return 0;
}
static int bits_in(VM *vm, int argc, SpValue *argv, uint16 *out) {
    double *d;
    int n;
    *out = 0;
    if (coords(vm, argc, argv, 1, &d, &n)) return 1;
    for (int i = 0; i < n; i++) {
        if (!(d[i] >= 1 && d[i] <= 16)) { free(d); return vm_set_error(vm, E_VALUE, "Values must be in range 1-16."); }
        *out = (uint16)(*out | 1 << ((int)d[i] - 1));
    }
    free(d);
    return 0;
}
static int bits_out(VM *vm, SpValue *ret, uint16 b) {
    SpValue r[16];
    int n = 0;
    for (int i = 0; i < 16; i++) if (b & 1 << i) r[n++] = v_int(i + 1);
    *ret = v_obj(T_ARRAY, array_from(vm, r, n));
    return 0;
}
FN(f_category) { UNUSED; SELF(b2Fixture, K_FIXTURE); return bits_out(vm, ret, b2Fixture_GetFilterData(s).categoryBits); }
FN(f_mask) { UNUSED; SELF(b2Fixture, K_FIXTURE); return bits_out(vm, ret, (uint16)~b2Fixture_GetFilterData(s).maskBits); }
FN(f_setcategory) { UNUSED; SELF(b2Fixture, K_FIXTURE); b2Filter f = b2Fixture_GetFilterData(s); if (bits_in(vm, argc, argv, &f.categoryBits)) return 1; b2Fixture_SetFilterData(s, f); return 0; }
FN(f_setmask) { UNUSED; SELF(b2Fixture, K_FIXTURE); b2Filter f = b2Fixture_GetFilterData(s); uint16 m; if (bits_in(vm, argc, argv, &m)) return 1; f.maskBits = (uint16)~m; b2Fixture_SetFilterData(s, f); return 0; }
FG(f_group, GETI, b2Fixture_GetFilterData(s).groupIndex)
FS(f_setgroup, b2Filter f = b2Fixture_GetFilterData(s); f.groupIndex = (int16)(int64_t)a[0]; b2Fixture_SetFilterData(s, f))
FN(f_box) { UNUSED; SELF(b2Fixture, K_FIXTURE); int32 ci; if (child_index(vm, argc, argv, 1, b2Fixture_GetShape(s), &ci)) return 1; if (!s->m_proxies || ci >= s->m_proxyCount) return vm_set_error(vm, E_RUNTIME, "Physics error: the body is not active"); return box(vm, ret, b2Fixture_GetAABB(s, ci)); }
FN(f_massdata) { UNUSED; SELF(b2Fixture, K_FIXTURE); b2MassData d; b2Fixture_GetMassData(s, &d); const float r[4] = {up(d.center.x), up(d.center.y), d.mass, d.I}; return floats(vm, ret, 4, r); }      /* this one leaves the inertia as it is */
static const NativeDesc fixture_methods[] = {COMMON, USERDATA, {"destroy", 1, -2, o_destroy}, {"getType", 1, -1, f_type}, {"setFriction", 1, -1, f_setfriction}, {"setRestitution", 1, -1, f_setrestitution},
    {"setDensity", 1, -1, f_setdensity}, {"setSensor", 1, -1, f_setsensor}, {"getFriction", 1, -1, f_friction}, {"getRestitution", 1, -1, f_restitution}, {"getDensity", 1, -1, f_density},
    {"isSensor", 1, -1, f_sensor}, {"getBody", 1, -1, f_body}, {"getShape", 1, -1, f_shape}, {"testPoint", 1, -1, f_test}, {"rayCast", 1, -1, f_ray}, {"setFilterData", 1, -1, f_setfilter},
    {"getFilterData", 1, -1, f_filter}, {"setCategory", 1, -1, f_setcategory}, {"getCategory", 1, -1, f_category}, {"setMask", 1, -1, f_setmask}, {"getMask", 1, -1, f_mask},
    {"getBoundingBox", 1, -1, f_box}, {"getMassData", 1, -1, f_massdata}, {"getGroupIndex", 1, -1, f_group}, {"setGroupIndex", 1, -1, f_setgroup}, {NULL, 0, 0, NULL}};

/* ---- contacts --------------------------------------------------------------------------------------------------------- */
#define CG(name, how, expr) how(name, b2Contact, K_CONTACT, expr)
#define CS(name, n, stmt) SETN(name, b2Contact, K_CONTACT, n, stmt)
FN(c_positions) {
    UNUSED; SELF(b2Contact, K_CONTACT);
    b2WorldManifold m;
    b2Contact_GetWorldManifold(s, &m);
    float r[2 * b2_maxManifoldPoints];
    const int n = b2Contact_GetManifold(s)->pointCount;
    for (int i = 0; i < n; i++) { r[2 * i] = up(m.points[i].x); r[2 * i + 1] = up(m.points[i].y); }
    return floats(vm, ret, 2 * n, r);
}
FN(c_normal) { UNUSED; SELF(b2Contact, K_CONTACT); b2WorldManifold m; memset(&m, 0, sizeof m); b2Contact_GetWorldManifold(s, &m); return pair(vm, ret, m.normal); }
CG(c_friction, GETF, b2Contact_GetFriction(s))
CG(c_restitution, GETF, b2Contact_GetRestitution(s))
CG(c_enabled, GETB, b2Contact_IsEnabled(s))
CG(c_touching, GETB, b2Contact_IsTouching(s))
CG(c_tangent, GETF, b2Contact_GetTangentSpeed(s))
CS(c_setfriction, 1, b2Contact_SetFriction(s, (float)a[0]))
CS(c_setrestitution, 1, b2Contact_SetRestitution(s, (float)a[0]))
CS(c_settangent, 1, b2Contact_SetTangentSpeed(s, (float)a[0]))
SETB(c_setenabled, b2Contact, K_CONTACT, b2Contact_SetEnabled(s, on))
FN(c_resetfriction) { UNUSED; SELF(b2Contact, K_CONTACT); b2Contact_ResetFriction(s); return 0; }
FN(c_resetrestitution) { UNUSED; SELF(b2Contact, K_CONTACT); b2Contact_ResetRestitution(s); return 0; }
FN(c_children) { UNUSED; SELF(b2Contact, K_CONTACT); const SpValue r[2] = {v_int(b2Contact_GetChildIndexA(s) + 1), v_int(b2Contact_GetChildIndexB(s) + 1)}; *ret = v_obj(T_ARRAY, array_from(vm, r, 2)); return 0; }
FN(c_fixtures) {
    UNUSED; SELF(b2Contact, K_CONTACT);
    const SpValue r[2] = {handle(b2Fixture_GetUserData(b2Contact_GetFixtureA(s))), handle(b2Fixture_GetUserData(b2Contact_GetFixtureB(s)))};
    *ret = v_obj(T_ARRAY, array_from(vm, r, 2));
    return 0;
}
static const NativeDesc contact_methods[] = {COMMON, {"isDestroyed", 1, -1, o_destroyed}, {"getPositions", 1, -1, c_positions}, {"getNormal", 1, -1, c_normal}, {"getFriction", 1, -1, c_friction},
    {"getRestitution", 1, -1, c_restitution}, {"isEnabled", 1, -1, c_enabled}, {"isTouching", 1, -1, c_touching}, {"setFriction", 1, -1, c_setfriction}, {"setRestitution", 1, -1, c_setrestitution},
    {"setEnabled", 1, -1, c_setenabled}, {"resetFriction", 1, -1, c_resetfriction}, {"resetRestitution", 1, -1, c_resetrestitution}, {"setTangentSpeed", 1, -1, c_settangent},
    {"getTangentSpeed", 1, -1, c_tangent}, {"getChildren", 1, -1, c_children}, {"getFixtures", 1, -1, c_fixtures}, {NULL, 0, 0, NULL}};

/* ---- worlds ----------------------------------------------------------------------------------------------------------- */
#define WG(name, how, expr) how(name, b2World, K_WORLD, expr)
static int finish_step(VM *vm, World *w);
FN(w_update) {
    UNUSED;
    double dt, vi, pi;
    SELF(b2World, K_WORLD);
    World *w = (World *)(void *)t_;
    if (nums(vm, argc, argv, 1, 1, &dt) || optnum(vm, argc, argv, 2, 8, &vi) || optnum(vm, argc, argv, 3, 3, &pi)) return 1;
    if (b2World_IsLocked(s)) return vm_set_error(vm, E_RUNTIME, "Box2D assertion failed: IsLocked() == false");
    b2World_Step(s, (float)dt, (int32)vi, (int32)pi);
    return finish_step(vm, w);
}
static int world_destroy(VM *vm, World *w) {
    b2World *b = w->t.p;
    if (!b) return 0;
    if (b2World_IsLocked(b)) { w->doomed = 1; return 0; }
    for (int i = 0; i < 5; i++) w->cb[i] = v_nil();
    for (b2Body *x = b2World_GetBodyList(b), *n; x; x = n) {
        n = b2Body_GetNext(x);
        if (x == w->ground) continue;
        SNativeObj *o = b2Body_GetUserData(x);
        b2World_DestroyBody(b, x);
        gone(o);
    }
    b2World_DestroyBody(b, w->ground);
    b2World_dtor(b);
    free(b);
    w->t.p = NULL;
    return check(vm);
}
static int finish_step(VM *vm, World *w) {
    for (int pass = 0; pass < 3; pass++)      /* bodies, then fixtures, then joints, as LÖVE does */
        for (size_t i = 0; i < w->nlate; i++) {
            const int k = kind_of(v_obj(T_NATIVE, w->late[i]));
            if ((k == K_BODY ? 0 : k == K_FIXTURE ? 1 : 2) == pass) destroy(w, w->late[i]);
        }
    w->nlate = 0;
    if (w->doomed) { w->doomed = 0; if (world_destroy(vm, w)) return 1; }
    return step_error(vm, w);
}
FN(w_destroy) { UNUSED; if (receiver(vm, argc, argv)) return 1; if (kind_of(argv[0]) != K_WORLD) return argerr(vm, 0, "World", argv[0]); return world_destroy(vm, (World *)(void *)thing(argv[0])); }
FN(w_setcallbacks) {
    UNUSED; SELF(b2World, K_WORLD);
    World *w = (World *)(void *)t_;
    for (int i = 0; i < 4; i++) {
        const SpValue v = i + 1 < argc ? argv[i + 1] : v_nil();
        if (v.type != T_NIL && v.type != T_FUNCTION) return argerr(vm, i + 1, "function", v);
    }
    for (int i = 0; i < 4; i++) {
        w->cb[i] = i + 1 < argc ? argv[i + 1] : v_nil();
        gc_wb(vm, &AS_NATIVE(argv[0])->h, w->cb[i]);
    }
    return 0;
}
FN(w_callbacks) { UNUSED; SELF(b2World, K_WORLD); *ret = v_obj(T_ARRAY, array_from(vm, ((World *)(void *)t_)->cb, 4)); return 0; }
FN(w_setfilter) {
    UNUSED; SELF(b2World, K_WORLD);
    const SpValue v = argc > 1 ? argv[1] : v_nil();
    if (v.type != T_NIL && v.type != T_FUNCTION) return argerr(vm, 1, "function", v);
    gc_wb(vm, &AS_NATIVE(argv[0])->h, v);
    ((World *)(void *)t_)->cb[4] = v;
    return 0;
}
FN(w_filter) { UNUSED; SELF(b2World, K_WORLD); *ret = ((World *)(void *)t_)->cb[4]; return 0; }
SETN(w_setgravity, b2World, K_WORLD, 2, b2World_SetGravity(s, dnv(a[0], a[1])))
WG(w_gravity, GETU, b2World_GetGravity(s))
SETN(w_shift, b2World, K_WORLD, 2, b2World_ShiftOrigin(s, dnv(a[0], a[1])))
SETB(w_setsleep, b2World, K_WORLD, b2World_SetAllowSleeping(s, on))
WG(w_sleep, GETB, b2World_GetAllowSleeping(s))
WG(w_locked, GETB, b2World_IsLocked(s))
WG(w_nbody, GETI, b2World_GetBodyCount(s) - 1)
WG(w_njoint, GETI, b2World_GetJointCount(s))
WG(w_ncontact, GETI, b2World_GetContactCount(s))
FN(w_bodies) {
    UNUSED; SELF(b2World, K_WORLD);
    List l;
    list_new(vm, &l, ret);
    for (b2Body *b = b2World_GetBodyList(s); b; b = b2Body_GetNext(b)) if (b2Body_GetUserData(b) && list_add(vm, &l, handle(b2Body_GetUserData(b)))) return 1;
    return 0;
}
FN(w_joints) {
    UNUSED; SELF(b2World, K_WORLD);
    List l;
    list_new(vm, &l, ret);
    for (b2Joint *j = b2World_GetJointList(s); j; j = b2Joint_GetNext(j)) if (list_add(vm, &l, handle(b2Joint_GetUserData(j)))) return 1;
    return 0;
}
FN(w_contacts) {
    UNUSED; SELF(b2World, K_WORLD);
    List l;
    list_new(vm, &l, ret);
    for (b2Contact *c = b2World_GetContactList(s); c; c = b2Contact_GetNext(c)) {
        SNativeObj *o = contact_obj((World *)(void *)t_, AS_NATIVE(argv[0]), c);
        if (!o || list_add(vm, &l, v_obj(T_NATIVE, o))) return 1;
    }
    return 0;
}
typedef struct { b2QueryCallback q; b2RayCastCallback r; VM *vm; SpValue f; int err; } Seek;
static bool seek_box(b2QueryCallback *q, b2Fixture *f) {
    Seek *k = (Seek *)(void *)((char *)q - offsetof(Seek, q));
    SpValue a = handle(b2Fixture_GetUserData(f)), r = v_nil();
    if (vm_call(k->vm, k->f, 1, &a, &r)) { k->err = 1; return false; }
    if (r.type == T_ARRAY) r = AS_ARRAY(r)->len ? array_get(AS_ARRAY(r), 0) : v_nil();
    return sp_truthy(r);
}
static float seek_ray(b2RayCastCallback *q, b2Fixture *f, b2Vec2 p, b2Vec2 n, float fr) {
    Seek *k = (Seek *)(void *)((char *)q - offsetof(Seek, r));
    SpValue a[6] = {handle(b2Fixture_GetUserData(f)), v_float((double)up(p.x)), v_float((double)up(p.y)), v_float((double)n.x), v_float((double)n.y), v_float((double)fr)}, r = v_nil();
    if (k->err) return 0;
    int argc = 6;
    if (k->f.type == T_FUNCTION && AS_FUNC(k->f)->proto && !AS_FUNC(k->f)->proto->has_rest && argc > AS_FUNC(k->f)->proto->nparams) argc = AS_FUNC(k->f)->proto->nparams;
    if (vm_call(k->vm, k->f, argc, a, &r)) { k->err = 1; return 0; }
    if (r.type == T_ARRAY) r = AS_ARRAY(r)->len ? array_get(AS_ARRAY(r), 0) : v_nil();
    if (r.type == T_INT) return (float)r.as.i;
    if (r.type == T_FLOAT) return (float)r.as.f;
    k->err = vm_set_error(k->vm, E_TYPE, "Raycast callback didn't return a number!");
    return 0;
}
static const b2QueryCallback_VT query_vt = {.ReportFixture = seek_box};
static const b2RayCastCallback_VT ray_vt = {.ReportFixture = seek_ray};
static int seek(VM *vm, int argc, SpValue *argv, int ray) {
    SELF(b2World, K_WORLD);
    double a[4];
    if (nums(vm, argc, argv, 1, 4, a)) return 1;
    if (argc < 6 || argv[5].type != T_FUNCTION) return argerr(vm, 5, "function", argc < 6 ? v_nil() : argv[5]);
    Seek k = {{&query_vt}, {&ray_vt}, vm, argv[5], 0};
    if (ray) b2World_RayCast(s, &k.r, dnv(a[0], a[1]), dnv(a[2], a[3]));
    else { b2AABB b; b.lowerBound = dnv(a[0], a[1]); b.upperBound = dnv(a[2], a[3]); b2World_QueryAABB(s, &k.q, b); }
    if (k.err) { phys_failed = NULL; return 1; }
    return check(vm);
}
FN(w_query) { UNUSED; return seek(vm, argc, argv, 0); }
FN(w_ray) { UNUSED; return seek(vm, argc, argv, 1); }
static const NativeDesc world_methods[] = {COMMON, {"isDestroyed", 1, -1, o_destroyed}, {"destroy", 1, -2, w_destroy}, {"update", 1, -2, w_update}, {"setCallbacks", 1, -1, w_setcallbacks}, {"getCallbacks", 1, -1, w_callbacks},
    {"setContactFilter", 1, -1, w_setfilter}, {"getContactFilter", 1, -1, w_filter}, {"setGravity", 1, -1, w_setgravity}, {"getGravity", 1, -1, w_gravity}, {"translateOrigin", 1, -1, w_shift},
    {"setSleepingAllowed", 1, -1, w_setsleep}, {"isSleepingAllowed", 1, -1, w_sleep}, {"isLocked", 1, -1, w_locked}, {"getBodyCount", 1, -1, w_nbody}, {"getJointCount", 1, -1, w_njoint},
    {"getContactCount", 1, -1, w_ncontact}, {"getBodies", 1, -1, w_bodies}, {"getJoints", 1, -1, w_joints}, {"getContacts", 1, -1, w_contacts}, {"getBodyList", 1, -1, w_bodies},
    {"getJointList", 1, -1, w_joints}, {"getContactList", 1, -1, w_contacts}, {"queryBoundingBox", 1, -2, w_query}, {"rayCast", 1, -2, w_ray}, {NULL, 0, 0, NULL}};

/* ---- joints ----------------------------------------------------------------------------------------------------------- */
#define JOINT(T) Thing *t_; if (want_joint(vm, argc, argv, 0, &t_)) return 1; T *s = t_->p; (void)s
#define JF(name, T, expr) FN(name) { UNUSED; JOINT(T); *ret = v_float((double)(expr)); return 0; }
#define JB(name, T, expr) FN(name) { UNUSED; JOINT(T); *ret = v_bool(expr); return 0; }
#define JV(name, T, expr) FN(name) { UNUSED; JOINT(T); return upair(vm, ret, expr); }
#define JS(name, T, n, stmt) FN(name) { UNUSED; JOINT(T); double a[n]; if (nums(vm, argc, argv, 1, n, a)) return 1; stmt; return phys_failed ? check(vm) : 0; }
#define JO(name, T, stmt) FN(name) { UNUSED; JOINT(T); if (argc < 2 || argv[1].type != T_BOOL) return argerr(vm, 1, "boolean", argc < 2 ? v_nil() : argv[1]); const bool on = argv[1].as.b; stmt; return 0; }
FN(j_type) {
    UNUSED; JOINT(b2Joint);
    static const char *const n[K_COUNT] = {[K_DISTANCE] = "distance", [K_FRICTION] = "friction", [K_GEAR] = "gear", [K_MOUSE] = "mouse", [K_PRISMATIC] = "prismatic", [K_PULLEY] = "pulley",
        [K_REVOLUTE] = "revolute", [K_ROPE] = "rope", [K_WELD] = "weld", [K_WHEEL] = "wheel", [K_MOTOR] = "motor"};
    return text(vm, ret, n[kind_of(argv[0])]);
}
FN(j_bodies) {
    UNUSED; JOINT(b2Joint);
    SpValue r[2] = {handle(b2Body_GetUserData(b2Joint_GetBodyA(s))), handle(b2Body_GetUserData(b2Joint_GetBodyB(s)))};
    if (kind_of(argv[0]) == K_MOUSE) { r[0] = r[1]; r[1] = v_nil(); }      /* its first body is the ground */
    *ret = v_obj(T_ARRAY, array_from(vm, r, 2));
    return 0;
}
FN(j_anchors) { UNUSED; JOINT(b2Joint); const b2Vec2 p = s->vt->GetAnchorA(s), q = s->vt->GetAnchorB(s); const float r[4] = {up(p.x), up(p.y), up(q.x), up(q.y)}; return floats(vm, ret, 4, r); }
FN(j_force) { UNUSED; JOINT(b2Joint); double a[1]; if (nums(vm, argc, argv, 1, 1, a)) return 1; return upair(vm, ret, s->vt->GetReactionForce(s, (float)a[0])); }
FN(j_torque) { UNUSED; JOINT(b2Joint); double a[1]; if (nums(vm, argc, argv, 1, 1, a)) return 1; *ret = v_float((double)up2(s->vt->GetReactionTorque(s, (float)a[0]))); return 0; }
JB(j_collide, b2Joint, b2Joint_GetCollideConnected(s))
#define JOINTS COMMON, USERDATA, {"destroy", 1, -2, o_destroy}, {"getType", 1, -1, j_type}, {"getBodies", 1, -1, j_bodies}, {"getAnchors", 1, -1, j_anchors}, {"getReactionForce", 1, -1, j_force}, \
    {"getReactionTorque", 1, -1, j_torque}, {"getCollideConnected", 1, -1, j_collide}
/* the converter that made box2d.inc keeps the functions named in this file; those the macro below puts together:
 * b2DistanceJoint_GetFrequency b2DistanceJoint_GetDampingRatio b2DistanceJoint_SetDampingRatio b2MouseJoint_GetFrequency b2MouseJoint_GetDampingRatio
 * b2MouseJoint_SetDampingRatio b2WeldJoint_GetFrequency b2WeldJoint_GetDampingRatio b2WeldJoint_SetDampingRatio */
#define SPRING(p, T) JF(p##_freq, T, T##_GetFrequency(s)) JF(p##_damp, T, T##_GetDampingRatio(s)) JS(p##_setdamp, T, 1, T##_SetDampingRatio(s, (float)a[0]))
#define SPRINGS(p) {"getFrequency", 1, -1, p##_freq}, {"setFrequency", 1, -1, p##_setfreq}, {"getDampingRatio", 1, -1, p##_damp}, {"setDampingRatio", 1, -1, p##_setdamp}

SPRING(jd, b2DistanceJoint)
JS(jd_setfreq, b2DistanceJoint, 1, b2DistanceJoint_SetFrequency(s, (float)a[0]))
JF(jd_length, b2DistanceJoint, up(b2DistanceJoint_GetLength(s)))
JS(jd_setlength, b2DistanceJoint, 1, b2DistanceJoint_SetLength(s, dn(a[0])))
static const NativeDesc distance_methods[] = {JOINTS, SPRINGS(jd), {"getLength", 1, -1, jd_length}, {"setLength", 1, -1, jd_setlength}, {NULL, 0, 0, NULL}};

JF(jf_force, b2FrictionJoint, up(b2FrictionJoint_GetMaxForce(s)))
JF(jf_torque, b2FrictionJoint, up2(b2FrictionJoint_GetMaxTorque(s)))
JS(jf_setforce, b2FrictionJoint, 1, b2FrictionJoint_SetMaxForce(s, dn(a[0])))
JS(jf_settorque, b2FrictionJoint, 1, b2FrictionJoint_SetMaxTorque(s, dn2(a[0])))
static const NativeDesc friction_methods[] = {JOINTS, {"getMaxForce", 1, -1, jf_force}, {"getMaxTorque", 1, -1, jf_torque}, {"setMaxForce", 1, -1, jf_setforce}, {"setMaxTorque", 1, -1, jf_settorque}, {NULL, 0, 0, NULL}};

JF(jg_ratio, b2GearJoint, b2GearJoint_GetRatio(s))
JS(jg_setratio, b2GearJoint, 1, b2GearJoint_SetRatio(s, (float)a[0]))
FN(jg_joints) { UNUSED; JOINT(b2GearJoint); const SpValue r[2] = {handle(b2Joint_GetUserData(b2GearJoint_GetJoint1(s))), handle(b2Joint_GetUserData(b2GearJoint_GetJoint2(s)))}; *ret = v_obj(T_ARRAY, array_from(vm, r, 2)); return 0; }
static const NativeDesc gear_methods[] = {JOINTS, {"getRatio", 1, -1, jg_ratio}, {"setRatio", 1, -1, jg_setratio}, {"getJoints", 1, -1, jg_joints}, {NULL, 0, 0, NULL}};

SPRING(jm, b2MouseJoint)
FN(jm_setfreq) {
    UNUSED; JOINT(b2MouseJoint);
    double a[1];
    if (nums(vm, argc, argv, 1, 1, a)) return 1;
    if ((float)a[0] <= FLT_EPSILON * 2) return vm_set_error(vm, E_VALUE, "MouseJoint frequency must be a positive number.");
    b2MouseJoint_SetFrequency(s, (float)a[0]);
    return 0;
}
JV(jm_target, b2MouseJoint, b2MouseJoint_GetTarget(s))
JS(jm_settarget, b2MouseJoint, 2, b2MouseJoint_SetTarget(s, dnv(a[0], a[1])))
JF(jm_force, b2MouseJoint, up(b2MouseJoint_GetMaxForce(s)))
JS(jm_setforce, b2MouseJoint, 1, b2MouseJoint_SetMaxForce(s, dn(a[0])))
static const NativeDesc mouse_methods[] = {JOINTS, SPRINGS(jm), {"getTarget", 1, -1, jm_target}, {"setTarget", 1, -1, jm_settarget}, {"getMaxForce", 1, -1, jm_force}, {"setMaxForce", 1, -1, jm_setforce}, {NULL, 0, 0, NULL}};

static int axis_of(VM *vm, SpValue *ret, b2Joint *j, b2Vec2 v) {      /* through metres and back, as LÖVE does */
    v.x = dn((double)v.x);
    v.y = dn((double)v.y);
    return upair(vm, ret, b2Body_GetWorldVector(b2Joint_GetBodyA(j), v));
}
JF(jp_trans, b2PrismaticJoint, up(b2PrismaticJoint_GetJointTranslation(s)))
JF(jp_speed, b2PrismaticJoint, up(b2PrismaticJoint_GetJointSpeed(s)))
JB(jp_motor, b2PrismaticJoint, b2PrismaticJoint_IsMotorEnabled(s))
JO(jp_setmotor, b2PrismaticJoint, b2PrismaticJoint_EnableMotor(s, on))
JF(jp_maxforce, b2PrismaticJoint, up(b2PrismaticJoint_GetMaxMotorForce(s)))
JS(jp_setmaxforce, b2PrismaticJoint, 1, b2PrismaticJoint_SetMaxMotorForce(s, dn(a[0])))
JF(jp_mspeed, b2PrismaticJoint, up(b2PrismaticJoint_GetMotorSpeed(s)))
JS(jp_setmspeed, b2PrismaticJoint, 1, b2PrismaticJoint_SetMotorSpeed(s, dn(a[0])))
FN(jp_mforce) { UNUSED; JOINT(b2PrismaticJoint); double a[1]; if (nums(vm, argc, argv, 1, 1, a)) return 1; *ret = v_float((double)up(b2PrismaticJoint_GetMotorForce(s, (float)a[0]))); return 0; }
JB(jp_limits, b2PrismaticJoint, b2PrismaticJoint_IsLimitEnabled(s))
JO(jp_setlimits, b2PrismaticJoint, b2PrismaticJoint_EnableLimit(s, on))
JF(jp_lower, b2PrismaticJoint, up(b2PrismaticJoint_GetLowerLimit(s)))
JF(jp_upper, b2PrismaticJoint, up(b2PrismaticJoint_GetUpperLimit(s)))
JS(jp_setlower, b2PrismaticJoint, 1, b2PrismaticJoint_SetLimits(s, dn(a[0]), b2PrismaticJoint_GetUpperLimit(s)))
JS(jp_setupper, b2PrismaticJoint, 1, b2PrismaticJoint_SetLimits(s, b2PrismaticJoint_GetLowerLimit(s), dn(a[0])))
JS(jp_setrange, b2PrismaticJoint, 2, b2PrismaticJoint_SetLimits(s, dn(a[0]), dn(a[1])))
FN(jp_range) { UNUSED; JOINT(b2PrismaticJoint); const float r[2] = {up(b2PrismaticJoint_GetLowerLimit(s)), up(b2PrismaticJoint_GetUpperLimit(s))}; return floats(vm, ret, 2, r); }
FN(jp_axis) { UNUSED; JOINT(b2PrismaticJoint); return axis_of(vm, ret, &s->base, b2PrismaticJoint_GetLocalAxisA(s)); }
JF(jp_ref, b2PrismaticJoint, b2PrismaticJoint_GetReferenceAngle(s))
#define LIMITS(p) {"areLimitsEnabled", 1, -1, p##_limits}, {"hasLimitsEnabled", 1, -1, p##_limits}, {"setLimitsEnabled", 1, -1, p##_setlimits}, {"getLowerLimit", 1, -1, p##_lower}, \
    {"getUpperLimit", 1, -1, p##_upper}, {"setLowerLimit", 1, -1, p##_setlower}, {"setUpperLimit", 1, -1, p##_setupper}, {"setLimits", 1, -1, p##_setrange}, {"getLimits", 1, -1, p##_range}
#define MOTOR(p) {"getJointSpeed", 1, -1, p##_speed}, {"isMotorEnabled", 1, -1, p##_motor}, {"setMotorEnabled", 1, -1, p##_setmotor}, {"getMotorSpeed", 1, -1, p##_mspeed}, {"setMotorSpeed", 1, -1, p##_setmspeed}
static const NativeDesc prismatic_methods[] = {JOINTS, MOTOR(jp), LIMITS(jp), {"getJointTranslation", 1, -1, jp_trans}, {"getMaxMotorForce", 1, -1, jp_maxforce}, {"setMaxMotorForce", 1, -1, jp_setmaxforce},
    {"getMotorForce", 1, -1, jp_mforce}, {"getAxis", 1, -1, jp_axis}, {"getReferenceAngle", 1, -1, jp_ref}, {NULL, 0, 0, NULL}};

FN(ju_ground) { UNUSED; JOINT(b2PulleyJoint); const b2Vec2 p = b2PulleyJoint_GetGroundAnchorA(s), q = b2PulleyJoint_GetGroundAnchorB(s); const float r[4] = {up(p.x), up(p.y), up(q.x), up(q.y)}; return floats(vm, ret, 4, r); }
JF(ju_lena, b2PulleyJoint, up(b2PulleyJoint_GetLengthA(s)))
JF(ju_lenb, b2PulleyJoint, up(b2PulleyJoint_GetLengthB(s)))
JF(ju_ratio, b2PulleyJoint, b2PulleyJoint_GetRatio(s))
static const NativeDesc pulley_methods[] = {JOINTS, {"getGroundAnchors", 1, -1, ju_ground}, {"getLengthA", 1, -1, ju_lena}, {"getLengthB", 1, -1, ju_lenb}, {"getRatio", 1, -1, ju_ratio}, {NULL, 0, 0, NULL}};

JF(jr_angle, b2RevoluteJoint, b2RevoluteJoint_GetJointAngle(s))
JF(jr_speed, b2RevoluteJoint, b2RevoluteJoint_GetJointSpeed(s))
JB(jr_motor, b2RevoluteJoint, b2RevoluteJoint_IsMotorEnabled(s))
JO(jr_setmotor, b2RevoluteJoint, b2RevoluteJoint_EnableMotor(s, on))
JF(jr_maxtorque, b2RevoluteJoint, up2(b2RevoluteJoint_GetMaxMotorTorque(s)))
JS(jr_setmaxtorque, b2RevoluteJoint, 1, b2RevoluteJoint_SetMaxMotorTorque(s, dn2(a[0])))
JF(jr_mspeed, b2RevoluteJoint, b2RevoluteJoint_GetMotorSpeed(s))
JS(jr_setmspeed, b2RevoluteJoint, 1, b2RevoluteJoint_SetMotorSpeed(s, (float)a[0]))
FN(jr_mtorque) { UNUSED; JOINT(b2RevoluteJoint); double a[1]; if (nums(vm, argc, argv, 1, 1, a)) return 1; *ret = v_float((double)up2(b2RevoluteJoint_GetMotorTorque(s, (float)a[0]))); return 0; }
JB(jr_limits, b2RevoluteJoint, b2RevoluteJoint_IsLimitEnabled(s))
JO(jr_setlimits, b2RevoluteJoint, b2RevoluteJoint_EnableLimit(s, on))
JF(jr_lower, b2RevoluteJoint, b2RevoluteJoint_GetLowerLimit(s))
JF(jr_upper, b2RevoluteJoint, b2RevoluteJoint_GetUpperLimit(s))
JS(jr_setlower, b2RevoluteJoint, 1, b2RevoluteJoint_SetLimits(s, (float)a[0], b2RevoluteJoint_GetUpperLimit(s)))
JS(jr_setupper, b2RevoluteJoint, 1, b2RevoluteJoint_SetLimits(s, b2RevoluteJoint_GetLowerLimit(s), (float)a[0]))
JS(jr_setrange, b2RevoluteJoint, 2, b2RevoluteJoint_SetLimits(s, (float)a[0], (float)a[1]))
FN(jr_range) { UNUSED; JOINT(b2RevoluteJoint); const float r[2] = {b2RevoluteJoint_GetLowerLimit(s), b2RevoluteJoint_GetUpperLimit(s)}; return floats(vm, ret, 2, r); }
JF(jr_ref, b2RevoluteJoint, b2RevoluteJoint_GetReferenceAngle(s))
static const NativeDesc revolute_methods[] = {JOINTS, MOTOR(jr), LIMITS(jr), {"getJointAngle", 1, -1, jr_angle}, {"getMaxMotorTorque", 1, -1, jr_maxtorque}, {"setMaxMotorTorque", 1, -1, jr_setmaxtorque},
    {"getMotorTorque", 1, -1, jr_mtorque}, {"getReferenceAngle", 1, -1, jr_ref}, {NULL, 0, 0, NULL}};

JF(jo_max, b2RopeJoint, up(b2RopeJoint_GetMaxLength(s)))
JS(jo_setmax, b2RopeJoint, 1, b2RopeJoint_SetMaxLength(s, dn(a[0])))
static const NativeDesc rope_methods[] = {JOINTS, {"getMaxLength", 1, -1, jo_max}, {"setMaxLength", 1, -1, jo_setmax}, {NULL, 0, 0, NULL}};

SPRING(jw, b2WeldJoint)
JS(jw_setfreq, b2WeldJoint, 1, b2WeldJoint_SetFrequency(s, (float)a[0]))
JF(jw_ref, b2WeldJoint, b2WeldJoint_GetReferenceAngle(s))
static const NativeDesc weld_methods[] = {JOINTS, SPRINGS(jw), {"getReferenceAngle", 1, -1, jw_ref}, {NULL, 0, 0, NULL}};

JF(jh_trans, b2WheelJoint, up(b2WheelJoint_GetJointTranslation(s)))
JF(jh_speed, b2WheelJoint, up(b2WheelJoint_GetJointSpeed(s)))
JB(jh_motor, b2WheelJoint, b2WheelJoint_IsMotorEnabled(s))
JO(jh_setmotor, b2WheelJoint, b2WheelJoint_EnableMotor(s, on))
JF(jh_mspeed, b2WheelJoint, b2WheelJoint_GetMotorSpeed(s))
JS(jh_setmspeed, b2WheelJoint, 1, b2WheelJoint_SetMotorSpeed(s, (float)a[0]))
JF(jh_maxtorque, b2WheelJoint, up2(b2WheelJoint_GetMaxMotorTorque(s)))
JS(jh_setmaxtorque, b2WheelJoint, 1, b2WheelJoint_SetMaxMotorTorque(s, dn2(a[0])))
FN(jh_mtorque) { UNUSED; JOINT(b2WheelJoint); double a[1]; if (nums(vm, argc, argv, 1, 1, a)) return 1; *ret = v_float((double)up2(b2WheelJoint_GetMotorTorque(s, (float)a[0]))); return 0; }
JF(jh_freq, b2WheelJoint, b2WheelJoint_GetSpringFrequencyHz(s))
JS(jh_setfreq, b2WheelJoint, 1, b2WheelJoint_SetSpringFrequencyHz(s, (float)a[0]))
JF(jh_damp, b2WheelJoint, b2WheelJoint_GetSpringDampingRatio(s))
JS(jh_setdamp, b2WheelJoint, 1, b2WheelJoint_SetSpringDampingRatio(s, (float)a[0]))
FN(jh_axis) { UNUSED; JOINT(b2WheelJoint); return axis_of(vm, ret, &s->base, b2WheelJoint_GetLocalAxisA(s)); }
static const NativeDesc wheel_methods[] = {JOINTS, MOTOR(jh), {"getJointTranslation", 1, -1, jh_trans}, {"getMaxMotorTorque", 1, -1, jh_maxtorque}, {"setMaxMotorTorque", 1, -1, jh_setmaxtorque},
    {"getMotorTorque", 1, -1, jh_mtorque}, {"getSpringFrequency", 1, -1, jh_freq}, {"setSpringFrequency", 1, -1, jh_setfreq}, {"getSpringDampingRatio", 1, -1, jh_damp},
    {"setSpringDampingRatio", 1, -1, jh_setdamp}, {"getAxis", 1, -1, jh_axis}, {NULL, 0, 0, NULL}};

JV(jt_offset, b2MotorJoint, b2MotorJoint_GetLinearOffset(s))
JS(jt_setoffset, b2MotorJoint, 2, b2MotorJoint_SetLinearOffset(s, dnv(a[0], a[1])))
JF(jt_angle, b2MotorJoint, b2MotorJoint_GetAngularOffset(s))
JS(jt_setangle, b2MotorJoint, 1, b2MotorJoint_SetAngularOffset(s, (float)a[0]))
JF(jt_force, b2MotorJoint, up(b2MotorJoint_GetMaxForce(s)))
JS(jt_setforce, b2MotorJoint, 1, b2MotorJoint_SetMaxForce(s, dn(a[0])))
JF(jt_torque, b2MotorJoint, up2(b2MotorJoint_GetMaxTorque(s)))
JS(jt_settorque, b2MotorJoint, 1, b2MotorJoint_SetMaxTorque(s, dn2(a[0])))
JF(jt_factor, b2MotorJoint, b2MotorJoint_GetCorrectionFactor(s))
JS(jt_setfactor, b2MotorJoint, 1, b2MotorJoint_SetCorrectionFactor(s, (float)a[0]))
static const NativeDesc motor_methods[] = {JOINTS, {"getLinearOffset", 1, -1, jt_offset}, {"setLinearOffset", 1, -1, jt_setoffset}, {"getAngularOffset", 1, -1, jt_angle}, {"setAngularOffset", 1, -1, jt_setangle},
    {"getMaxForce", 1, -1, jt_force}, {"setMaxForce", 1, -1, jt_setforce}, {"getMaxTorque", 1, -1, jt_torque}, {"setMaxTorque", 1, -1, jt_settorque}, {"getCorrectionFactor", 1, -1, jt_factor},
    {"setCorrectionFactor", 1, -1, jt_setfactor}, {NULL, 0, 0, NULL}};

#define CLS(k, n, m) [k] = {n, m, thing_release, thing_trace}
static const NativeClass phys_cls[K_COUNT] = {[K_WORLD] = {"World", world_methods, world_release, world_trace}, CLS(K_BODY, "Body", body_methods), CLS(K_FIXTURE, "Fixture", fixture_methods),
    CLS(K_CONTACT, "Contact", contact_methods), CLS(K_CIRCLE, "CircleShape", circle_methods), CLS(K_POLYGON, "PolygonShape", polygon_methods), CLS(K_EDGE, "EdgeShape", edge_methods),
    CLS(K_CHAIN, "ChainShape", chain_methods), CLS(K_DISTANCE, "DistanceJoint", distance_methods), CLS(K_FRICTION, "FrictionJoint", friction_methods), CLS(K_GEAR, "GearJoint", gear_methods),
    CLS(K_MOUSE, "MouseJoint", mouse_methods), CLS(K_PRISMATIC, "PrismaticJoint", prismatic_methods), CLS(K_PULLEY, "PulleyJoint", pulley_methods), CLS(K_REVOLUTE, "RevoluteJoint", revolute_methods),
    CLS(K_ROPE, "RopeJoint", rope_methods), CLS(K_WELD, "WeldJoint", weld_methods), CLS(K_WHEEL, "WheelJoint", wheel_methods), CLS(K_MOTOR, "MotorJoint", motor_methods)};

/* ---- the module's functions: argv[0] is the first argument, so numbering starts one lower than above ------------------- */
/* the helpers count from argv[0] = the receiver; here they are given argv - 1, whose element 0 is never read */
#define ARGS SpValue *av = argv - 1; const int ac = argc + 1
FN(m_world) {
    ARGS;
    double gx, gy;
    if (optnum(vm, ac, av, 1, 0, &gx) || optnum(vm, ac, av, 2, 0, &gy)) return 1;
    SNativeObj *o = make(vm, K_WORLD, NULL, NULL);
    World *w = o->data;
    *ret = v_obj(T_NATIVE, o);
    for (int i = 0; i < 5; i++) w->cb[i] = v_nil();
    w->t.user = *ret;
    w->vm = vm;
    w->listener.vt = &listener_vt;
    w->filter.vt = &filter_vt;
    w->bye.vt = &bye_vt;
    b2World *b = b2World_ctor(room(sizeof *b), dnv(gx, gy));
    w->t.p = b;
    b2World_SetAllowSleeping(b, optbool(ac, av, 3, 1));
    b2World_SetContactListener(b, &w->listener);
    b2World_SetContactFilter(b, &w->filter);
    b2World_SetDestructionListener(b, &w->bye);
    b2BodyDef d;
    b2BodyDef_ctor(&d);
    w->ground = b2World_CreateBody(b, &d);
    return check(vm);
}
FN(m_body) {
    ARGS;
    Thing *w;
    double x, y;
    int32 kind = 0;
    if (want(vm, ac, av, 1, K_WORLD, &w) || optnum(vm, ac, av, 2, 0, &x) || optnum(vm, ac, av, 3, 0, &y) || (!absent(ac, av, 4) && body_type(vm, av[4], &kind))) return 1;
    b2BodyDef d;
    b2BodyDef_ctor(&d);
    d.position = dnv(x, y);
    SNativeObj *o = make(vm, K_BODY, NULL, AS_NATIVE(av[1]));
    *ret = v_obj(T_NATIVE, o);
    d.userData = o;
    b2Body *b = b2World_CreateBody(w->p, &d);
    if (!b || phys_failed) return check(vm);
    b2Body_SetType(b, kind);
    ((Thing *)o->data)->p = b;
    gc_wb(vm, &AS_NATIVE(av[1])->h, *ret);
    return check(vm);
}
FN(m_fixture) {
    ARGS;
    Thing *b, *s;
    double density;
    if (want(vm, ac, av, 1, K_BODY, &b) || want_shape(vm, ac, av, 2, &s) || optnum(vm, ac, av, 3, 1, &density)) return 1;
    SNativeObj *o = make(vm, K_FIXTURE, NULL, b->world);
    *ret = v_obj(T_NATIVE, o);
    b2FixtureDef d;
    b2FixtureDef_ctor(&d);
    d.shape = s->p;
    d.userData = o;
    d.density = (float)density;
    b2Fixture *f = b2Body_CreateFixture(b->p, &d);
    if (!f) return check(vm);
    ((Thing *)o->data)->p = f;
    gc_wb(vm, &b->world->h, *ret);
    return check(vm);
}
FN(m_circle) {
    ARGS;
    double a[3] = {0, 0, 0};
    if (argc == 1 ? nums(vm, ac, av, 1, 1, a + 2) : argc == 3 ? nums(vm, ac, av, 1, 3, a) : vm_set_error(vm, E_TYPE, "Incorrect number of parameters")) return 1;
    b2CircleShape *s = b2CircleShape_ctor(room(sizeof *s));
    s->m_p = dnv(a[0], a[1]);
    s->base.m_radius = dn(a[2]);
    return new_shape(vm, K_CIRCLE, &s->base, ret);
}
FN(m_rectangle) {
    ARGS;
    double a[5] = {0, 0, 0, 0, 0};
    if (argc == 2 ? nums(vm, ac, av, 1, 2, a + 2) : argc == 4 || argc == 5 ? nums(vm, ac, av, 1, 4, a) || optnum(vm, ac, av, 5, 0, a + 4) : vm_set_error(vm, E_TYPE, "Incorrect number of parameters")) return 1;
    b2PolygonShape *s = b2PolygonShape_ctor(room(sizeof *s));
    b2PolygonShape_SetAsBox_2(s, dn((double)((float)a[2] / 2.0f)), dn((double)((float)a[3] / 2.0f)), dnv(a[0], a[1]), (float)a[4]);
    return new_shape(vm, K_POLYGON, &s->base, ret);
}
FN(m_edge) {
    ARGS;
    double a[4];
    if (nums(vm, ac, av, 1, 4, a)) return 1;
    b2EdgeShape *s = b2EdgeShape_ctor(room(sizeof *s));
    b2EdgeShape_Set(s, dnv(a[0], a[1]), dnv(a[2], a[3]));
    return new_shape(vm, K_EDGE, &s->base, ret);
}
FN(m_polygon) {
    ARGS;
    double *d;
    int n;
    b2Vec2 v[b2_maxPolygonVertices];
    if (coords(vm, ac, av, 1, &d, &n)) return 1;
    int rc = n % 2 ? vm_set_error(vm, E_VALUE, "Number of vertex components must be a multiple of two.")
        : n < 6 ? vm_set_error(vm, E_VALUE, "Expected a minimum of 3 vertices, got %d.", n / 2)
        : n > 2 * b2_maxPolygonVertices ? vm_set_error(vm, E_VALUE, "Expected a maximum of %d vertices, got %d.", b2_maxPolygonVertices, n / 2) : 0;
    for (int i = 0; !rc && i < n / 2; i++) v[i] = dnv(d[2 * i], d[2 * i + 1]);
    free(d);
    if (rc) return rc;
    b2PolygonShape *s = b2PolygonShape_ctor(room(sizeof *s));
    b2PolygonShape_Set(s, v, n / 2);
    return new_shape(vm, K_POLYGON, &s->base, ret);
}
FN(m_chain) {
    ARGS;
    double *d;
    int n;
    if (argc < 1 || argv[0].type != T_BOOL) return argerr(vm, 1, "boolean", argc < 1 ? v_nil() : argv[0]);
    if (coords(vm, ac, av, 2, &d, &n)) return 1;
    const int loop = argv[0].as.b;
    if (n % 2 || n / 2 < (loop ? 3 : 2)) {
        free(d);
        return n % 2 ? vm_set_error(vm, E_VALUE, "Number of vertex components must be a multiple of two.")
            : vm_set_error(vm, E_RUNTIME, "Box2D assertion failed: count >= %d", loop ? 3 : 2);
    }
    b2Vec2 *v = room((size_t)(n / 2) * sizeof *v);
    for (int i = 0; i < n / 2; i++) v[i] = dnv(d[2 * i], d[2 * i + 1]);
    free(d);
    b2ChainShape *s = b2ChainShape_ctor(room(sizeof *s));
    if (loop) b2ChainShape_CreateLoop(s, v, n / 2);
    else b2ChainShape_CreateChain(s, v, n / 2);
    free(v);
    return new_shape(vm, K_CHAIN, &s->base, ret);
}

static int join(VM *vm, int kind, SNativeObj *world, b2JointDef *def, SpValue *ret) {
    World *w = world_of(world);
    if (check(vm)) return 1;
    if (def->bodyA == def->bodyB) return vm_set_error(vm, E_RUNTIME, "Box2D assertion failed: def->bodyA != def->bodyB");
    SNativeObj *o = make(vm, kind, NULL, world);
    *ret = v_obj(T_NATIVE, o);
    def->userData = o;
    b2Joint *j = b2World_CreateJoint(w->t.p, def);
    if (!j) return check(vm);
    ((Thing *)o->data)->p = j;
    gc_wb(vm, &world->h, *ret);
    return check(vm);
}
static int two(VM *vm, int ac, SpValue *av, Thing **a, Thing **b) {
    if (want(vm, ac, av, 1, K_BODY, a) || want(vm, ac, av, 2, K_BODY, b)) return 1;
    return (*a)->world == (*b)->world ? 0 : vm_set_error(vm, E_RUNTIME, "the bodies are in different worlds");
}
/* xA, yA[, xB, yB][, extra numbers][, collide][, reference angle]: what most joints take from argument 3 on */
static int anchors(VM *vm, int ac, SpValue *av, int extra, double *a, double *e, int *collide, int *next) {
    const int both = ac - 1 >= 6 + extra;
    if (nums(vm, ac, av, 3, both ? 4 : 2, a)) return 1;
    if (!both) { a[2] = a[0]; a[3] = a[1]; }
    const int i = both ? 7 : 5;
    if (extra && nums(vm, ac, av, i, extra, e)) return 1;
    *collide = optbool(ac, av, i + extra, 0);
    *next = i + extra + 1;
    return 0;
}
FN(m_distance) {
    ARGS; Thing *p, *q; double a[4];
    if (two(vm, ac, av, &p, &q) || nums(vm, ac, av, 3, 4, a)) return 1;
    b2DistanceJointDef d;
    b2DistanceJointDef_ctor(&d);
    b2DistanceJointDef_Initialize(&d, p->p, q->p, dnv(a[0], a[1]), dnv(a[2], a[3]));
    d.base.collideConnected = optbool(ac, av, 7, 0);
    return join(vm, K_DISTANCE, p->world, &d.base, ret);
}
FN(m_mouse) {
    ARGS; Thing *p; double a[2];
    if (want(vm, ac, av, 1, K_BODY, &p) || nums(vm, ac, av, 2, 2, a)) return 1;
    if (b2Body_GetType(p->p) == 1) return vm_set_error(vm, E_RUNTIME, "Cannot attach a MouseJoint to a kinematic body");
    b2MouseJointDef d;
    b2MouseJointDef_ctor(&d);
    d.base.bodyA = world_of(p->world)->ground;
    d.base.bodyB = p->p;
    d.maxForce = 1000.0f * b2Body_GetMass(p->p);
    d.target = dnv(a[0], a[1]);
    return join(vm, K_MOUSE, p->world, &d.base, ret);
}
FN(m_revolute) {
    ARGS; Thing *p, *q; double a[4], r; int c, n;
    if (two(vm, ac, av, &p, &q) || anchors(vm, ac, av, 0, a, NULL, &c, &n)) return 1;
    b2RevoluteJointDef d;
    b2RevoluteJointDef_ctor(&d);
    b2RevoluteJointDef_Initialize(&d, p->p, q->p, dnv(a[0], a[1]));
    d.localAnchorB = b2Body_GetLocalPoint(q->p, dnv(a[2], a[3]));
    d.base.collideConnected = c;
    if (n == 8 && !absent(ac, av, 8)) { if (nums(vm, ac, av, 8, 1, &r)) return 1; d.referenceAngle = (float)r; }
    return join(vm, K_REVOLUTE, p->world, &d.base, ret);
}
FN(m_prismatic) {
    ARGS; Thing *p, *q; double a[4], e[2], r; int c, n;
    if (two(vm, ac, av, &p, &q) || anchors(vm, ac, av, 2, a, e, &c, &n)) return 1;
    b2PrismaticJointDef d;
    b2PrismaticJointDef_ctor(&d);
    b2PrismaticJointDef_Initialize(&d, p->p, q->p, dnv(a[0], a[1]), vec(e[0], e[1]));
    d.localAnchorB = b2Body_GetLocalPoint(q->p, dnv(a[2], a[3]));
    d.lowerTranslation = 0.0f;
    d.upperTranslation = 100.0f;
    d.enableLimit = true;
    d.base.collideConnected = c;
    if (n == 10 && !absent(ac, av, 10)) { if (nums(vm, ac, av, 10, 1, &r)) return 1; d.referenceAngle = (float)r; }
    return join(vm, K_PRISMATIC, p->world, &d.base, ret);
}
FN(m_pulley) {
    ARGS; Thing *p, *q; double a[8], r;
    if (two(vm, ac, av, &p, &q) || nums(vm, ac, av, 3, 8, a) || optnum(vm, ac, av, 11, 1, &r)) return 1;
    b2PulleyJointDef d;
    b2PulleyJointDef_ctor(&d);
    b2PulleyJointDef_Initialize(&d, p->p, q->p, dnv(a[0], a[1]), dnv(a[2], a[3]), dnv(a[4], a[5]), dnv(a[6], a[7]), (float)r);
    d.base.collideConnected = optbool(ac, av, 12, 1);
    return join(vm, K_PULLEY, p->world, &d.base, ret);
}
FN(m_gear) {
    ARGS; Thing *p, *q; double r;
    if (want_joint(vm, ac, av, 1, &p) || want_joint(vm, ac, av, 2, &q) || optnum(vm, ac, av, 3, 1, &r)) return 1;
    for (int i = 1; i <= 2; i++) if (kind_of(av[i]) != K_REVOLUTE && kind_of(av[i]) != K_PRISMATIC) return vm_set_error(vm, E_RUNTIME, "Box2D assertion failed: a gear joins revolute and prismatic joints");
    b2GearJointDef d;
    b2GearJointDef_ctor(&d);
    d.joint1 = p->p;
    d.joint2 = q->p;
    d.base.bodyA = b2Joint_GetBodyB(p->p);
    d.base.bodyB = b2Joint_GetBodyB(q->p);
    d.ratio = (float)r;
    d.base.collideConnected = optbool(ac, av, 4, 0);
    return join(vm, K_GEAR, p->world, &d.base, ret);
}
FN(m_friction) {
    ARGS; Thing *p, *q; double a[4]; int c, n;
    if (two(vm, ac, av, &p, &q) || anchors(vm, ac, av, 0, a, NULL, &c, &n)) return 1;
    b2FrictionJointDef d;
    b2FrictionJointDef_ctor(&d);
    b2FrictionJointDef_Initialize(&d, p->p, q->p, dnv(a[0], a[1]));
    d.localAnchorB = b2Body_GetLocalPoint(q->p, dnv(a[2], a[3]));
    d.base.collideConnected = c;
    return join(vm, K_FRICTION, p->world, &d.base, ret);
}
FN(m_weld) {
    ARGS; Thing *p, *q; double a[4], r; int c, n;
    if (two(vm, ac, av, &p, &q) || anchors(vm, ac, av, 0, a, NULL, &c, &n)) return 1;
    b2WeldJointDef d;
    b2WeldJointDef_ctor(&d);
    b2WeldJointDef_Initialize(&d, p->p, q->p, dnv(a[0], a[1]));
    d.localAnchorB = b2Body_GetLocalPoint(q->p, dnv(a[2], a[3]));
    d.base.collideConnected = c;
    if (n == 8 && !absent(ac, av, 8)) { if (nums(vm, ac, av, 8, 1, &r)) return 1; d.referenceAngle = (float)r; }
    return join(vm, K_WELD, p->world, &d.base, ret);
}
FN(m_wheel) {
    ARGS; Thing *p, *q; double a[4], e[2]; int c, n;
    if (two(vm, ac, av, &p, &q) || anchors(vm, ac, av, 2, a, e, &c, &n)) return 1;
    b2WheelJointDef d;
    b2WheelJointDef_ctor(&d);
    b2WheelJointDef_Initialize(&d, p->p, q->p, dnv(a[0], a[1]), vec(e[0], e[1]));
    d.localAnchorB = b2Body_GetLocalPoint(q->p, dnv(a[2], a[3]));
    d.base.collideConnected = c;
    return join(vm, K_WHEEL, p->world, &d.base, ret);
}
FN(m_rope) {
    ARGS; Thing *p, *q; double a[5];
    if (two(vm, ac, av, &p, &q) || nums(vm, ac, av, 3, 5, a)) return 1;
    b2RopeJointDef d;
    b2RopeJointDef_ctor(&d);
    d.base.bodyA = p->p;
    d.base.bodyB = q->p;
    d.localAnchorA = b2Body_GetLocalPoint(p->p, dnv(a[0], a[1]));
    d.localAnchorB = b2Body_GetLocalPoint(q->p, dnv(a[2], a[3]));
    d.maxLength = dn(a[4]);
    d.base.collideConnected = optbool(ac, av, 8, 0);
    return join(vm, K_ROPE, p->world, &d.base, ret);
}
FN(m_motor) {
    ARGS; Thing *p, *q; double f;
    if (two(vm, ac, av, &p, &q)) return 1;
    b2MotorJointDef d;
    b2MotorJointDef_ctor(&d);
    b2MotorJointDef_Initialize(&d, p->p, q->p);
    if (!absent(ac, av, 3)) { if (nums(vm, ac, av, 3, 1, &f)) return 1; d.correctionFactor = (float)f; d.base.collideConnected = optbool(ac, av, 4, 0); }
    return join(vm, K_MOTOR, p->world, &d.base, ret);
}
FN(m_getdistance) {
    ARGS; Thing *p, *q;
    if (want(vm, ac, av, 1, K_FIXTURE, &p) || want(vm, ac, av, 2, K_FIXTURE, &q)) return 1;
    b2DistanceInput in;
    b2DistanceOutput o;
    b2SimplexCache c;
    c.count = 0;
    b2DistanceProxy_ctor(&in.proxyA);
    b2DistanceProxy_ctor(&in.proxyB);
    b2DistanceProxy_Set(&in.proxyA, b2Fixture_GetShape(p->p), 0);
    b2DistanceProxy_Set(&in.proxyB, b2Fixture_GetShape(q->p), 0);
    in.transformA = b2Body_GetTransform(b2Fixture_GetBody(p->p));
    in.transformB = b2Body_GetTransform(b2Fixture_GetBody(q->p));
    in.useRadii = true;
    b2Distance_2(&o, &c, &in);
    const float r[5] = {up(o.distance), up(o.pointA.x), up(o.pointA.y), up(o.pointB.x), up(o.pointB.y)};
    return check(vm) || floats(vm, ret, 5, r);
}
FN(m_setmeter) {
    ARGS; double m; (void)ret;
    if (nums(vm, ac, av, 1, 1, &m)) return 1;
    if (!(m >= 1)) return vm_set_error(vm, E_VALUE, "Physics error: invalid meter");
    meter = m;
    return 0;
}
FN(m_getmeter) { UNUSED; *ret = v_float(meter); return 0; }

const NativeDesc lib_phys_fns[] = {
    {"newWorld", 0, -1, m_world}, {"newBody", 0, -1, m_body}, {"newFixture", 0, -1, m_fixture}, {"newCircleShape", 0, -1, m_circle}, {"newRectangleShape", 0, -1, m_rectangle},
    {"newPolygonShape", 0, -1, m_polygon}, {"newEdgeShape", 0, -1, m_edge}, {"newChainShape", 0, -1, m_chain}, {"newDistanceJoint", 0, -1, m_distance}, {"newMouseJoint", 0, -1, m_mouse},
    {"newRevoluteJoint", 0, -1, m_revolute}, {"newPrismaticJoint", 0, -1, m_prismatic}, {"newPulleyJoint", 0, -1, m_pulley}, {"newGearJoint", 0, -1, m_gear}, {"newFrictionJoint", 0, -1, m_friction},
    {"newWeldJoint", 0, -1, m_weld}, {"newWheelJoint", 0, -1, m_wheel}, {"newRopeJoint", 0, -1, m_rope}, {"newMotorJoint", 0, -1, m_motor}, {"getDistance", 0, -1, m_getdistance},
    {"getMeter", 0, -1, m_getmeter}, {"setMeter", 0, -1, m_setmeter}, {NULL, 0, 0, NULL}};
