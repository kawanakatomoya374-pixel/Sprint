/* _android: the screen of an Android app for the `window` module's "android" backend (Android only; a stub elsewhere).
 *
 * The same interface as lib_win32.c, over a NativeActivity (android/main.c gives the android_app). The frame is drawn
 * into a buffer of the surface's shape with the canvas centred in it, and the compositor scales it to the screen.
 * Touches become "touch" events, and the first finger is the left mouse button as well (games written for a mouse work).
 * The back key is the key "escape". */
#include "sp.h"
#include <string.h>

#if !defined(__ANDROID__)
static int and_unsupported(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)argv; (void)ret;
    return vm_set_error(vm, E_RUNTIME, "the android backend is only available on Android");
}
const NativeDesc lib_android_fns[] = {{"open", 3, 3, and_unsupported}, {NULL, 0, 0, NULL}};
#else
#include <android_native_app_glue.h>
#include <android/window.h>
#include "canvas.h"

struct android_app *sp_android_app;   /* set by android_main */
void snd_app_paused(int on);          /* lib_snd.c */

typedef struct AWin {
    int w, h, open;           /* the canvas size the program asked for */
    int bw, bh, ox, oy;       /* the buffer, and where the canvas is in it */
    int sw, sh;               /* the surface in screen pixels (touches are in these) */
    int primary;              /* the pointer id that is the mouse, or -1 */
    SArray *out;              /* the events of the poll that is running */
    VM *vm;
} AWin;

static AWin *cur;

static STable *new_event(VM *vm, SArray *out, const char *type) {
    STable *t = vm_new_table(vm, 6);
    (void)array_push(vm, out, v_obj(T_TABLE, t));
    table_set_str(vm, t, "type", 4, v_obj(T_STRING, vm_new_string(vm, type, strlen(type))));
    return t;
}
static void set_int(VM *vm, STable *t, const char *k, int64_t v) { table_set_str(vm, t, k, strlen(k), v_int(v)); }
static void set_str(VM *vm, STable *t, const char *k, const char *s) { table_set_str(vm, t, k, strlen(k), v_obj(T_STRING, vm_new_string(vm, s, strlen(s)))); }

/* a position on the screen as one on the canvas */
static void to_canvas(const AWin *w, float sx, float sy, int *x, int *y) {
    *x = w->sw > 0 ? (int)(sx * (float)w->bw / (float)w->sw) - w->ox : 0;
    *y = w->sh > 0 ? (int)(sy * (float)w->bh / (float)w->sh) - w->oy : 0;
}

static void touch(AWin *w, const char *what, int id, float sx, float sy) {
    VM *vm = w->vm;
    int x, y;
    to_canvas(w, sx, sy, &x, &y);
    STable *t = new_event(vm, w->out, "touch");
    set_str(vm, t, "what", what);
    set_int(vm, t, "id", id + 1);
    set_int(vm, t, "x", x);
    set_int(vm, t, "y", y);
    const int press = strcmp(what, "pressed") == 0;
    if (press && w->primary < 0) w->primary = id;
    if (id != w->primary) return;
    if (press || strcmp(what, "moved") == 0) {
        t = new_event(vm, w->out, "mouse_move");
        set_int(vm, t, "x", x);
        set_int(vm, t, "y", y);
    }
    if (press || strcmp(what, "released") == 0) {
        t = new_event(vm, w->out, press ? "mouse_down" : "mouse_up");
        set_int(vm, t, "x", x);
        set_int(vm, t, "y", y);
        set_int(vm, t, "button", 1);
        set_str(vm, t, "mods", "");
        if (press) set_int(vm, t, "clicks", 1);
        else w->primary = -1;
    }
}

static int32_t on_input(struct android_app *app, AInputEvent *e) {
    (void)app;
    AWin *w = cur;
    if (!w || !w->out) return 0;
    if (AInputEvent_getType(e) == AINPUT_EVENT_TYPE_KEY) {
        if (AKeyEvent_getKeyCode(e) != AKEYCODE_BACK) return 0;
        const int down = AKeyEvent_getAction(e) == AKEY_EVENT_ACTION_DOWN;
        STable *t = new_event(w->vm, w->out, down ? "key_down" : "key_up");
        set_str(w->vm, t, "key", "escape");
        set_int(w->vm, t, "code", 41);
        if (down) table_set_str(w->vm, t, "repeat", 6, v_bool(AKeyEvent_getRepeatCount(e) > 0));
        return 1;
    }
    if (AInputEvent_getType(e) != AINPUT_EVENT_TYPE_MOTION) return 0;
    const int32_t a = AMotionEvent_getAction(e), kind = a & AMOTION_EVENT_ACTION_MASK;
    const size_t at = (size_t)((a & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    const size_t n = AMotionEvent_getPointerCount(e);
    for (size_t i = 0; i < n; i++) {
        const char *what = NULL;
        if (kind == AMOTION_EVENT_ACTION_MOVE) what = "moved";
        else if (kind == AMOTION_EVENT_ACTION_CANCEL) what = "released";
        else if (i != at) continue;
        else if (kind == AMOTION_EVENT_ACTION_DOWN || kind == AMOTION_EVENT_ACTION_POINTER_DOWN) what = "pressed";
        else if (kind == AMOTION_EVENT_ACTION_UP || kind == AMOTION_EVENT_ACTION_POINTER_UP) what = "released";
        else continue;
        touch(w, what, AMotionEvent_getPointerId(e, i), AMotionEvent_getX(e, i), AMotionEvent_getY(e, i));
    }
    return 1;
}

/* the buffer: the smallest one of the surface's shape that holds the canvas */
static void layout(AWin *w) {
    ANativeWindow *s = sp_android_app->window;
    if (!s) return;
    /* a geometry set before would be what getWidth answers: ask for the surface's own first */
    (void)ANativeWindow_setBuffersGeometry(s, 0, 0, WINDOW_FORMAT_RGBA_8888);
    w->sw = ANativeWindow_getWidth(s);
    w->sh = ANativeWindow_getHeight(s);
    if (w->sw <= 0 || w->sh <= 0) return;
    w->bw = w->w;
    w->bh = (int)(((int64_t)w->w * w->sh + w->sw - 1) / w->sw);
    if (w->bh < w->h) {
        w->bh = w->h;
        w->bw = (int)(((int64_t)w->h * w->sw + w->sh - 1) / w->sh);
    }
    w->ox = (w->bw - w->w) / 2;
    w->oy = (w->bh - w->h) / 2;
    (void)ANativeWindow_setBuffersGeometry(s, w->bw, w->bh, WINDOW_FORMAT_RGBA_8888);
}

static void on_cmd(struct android_app *app, int32_t cmd) {
    (void)app;
    if (cmd == APP_CMD_PAUSE) snd_app_paused(1);
    if (cmd == APP_CMD_RESUME) snd_app_paused(0);
    AWin *w = cur;
    if (!w) return;
    if (cmd == APP_CMD_INIT_WINDOW || cmd == APP_CMD_WINDOW_RESIZED || cmd == APP_CMD_CONFIG_CHANGED) layout(w);
    if (w->out && (cmd == APP_CMD_INIT_WINDOW || cmd == APP_CMD_TERM_WINDOW)) {
        STable *t = new_event(w->vm, w->out, "visible");
        table_set_str(w->vm, t, "on", 2, v_bool(cmd == APP_CMD_INIT_WINDOW));
    }
    if (w->out && (cmd == APP_CMD_GAINED_FOCUS || cmd == APP_CMD_LOST_FOCUS)) {
        STable *t = new_event(w->vm, w->out, "focus");
        table_set_str(w->vm, t, "on", 2, v_bool(cmd == APP_CMD_GAINED_FOCUS));
    }
}

/* handles what is waiting; the first wait is at most ms */
static void pump(int ms) {
    struct android_app *app = sp_android_app;
    int events = 0;
    struct android_poll_source *src = NULL;
    for (int k = 0; k < 256 && !app->destroyRequested; k++) {
        if (ALooper_pollOnce(ms, NULL, &events, (void **)&src) < 0) break;
        ms = 0;
        if (src) src->process(app, src);
    }
}

static AWin *self_win(VM *vm, SpValue v) {
    AWin *w = (AWin *)((SNativeObj *)v.as.o)->data;
    if (!w->open) { (void)vm_set_error(vm, E_VALUE, "the window is closed"); return NULL; }
    return w;
}

static int am_poll(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    AWin *w = self_win(vm, argv[0]);
    if (!w) return 1;
    if (argv[1].type != T_INT) return vm_set_error(vm, E_TYPE, "timeout must be an int (milliseconds)");
    int64_t ms = argv[1].as.i;
    if (ms < 0) ms = 0;
    if (ms > 60000) ms = 60000;
    SArray *out = vm_new_array(vm, 8);
    *ret = v_obj(T_ARRAY, out);
    w->out = out;
    w->vm = vm;
    pump((int)ms);
    /* away from the screen: wait there, nothing is drawn; the program hears of it first (love.focus, love.visible) */
    while (!sp_android_app->window && !sp_android_app->destroyRequested && out->len == 0) pump(250);
    if (sp_android_app->destroyRequested) (void)new_event(vm, out, "quit");
    w->out = NULL;
    return 0;
}

static int am_present(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    AWin *w = self_win(vm, argv[0]);
    if (!w) return 1;
    int cw = 0, ch = 0;
    const uint32_t *px = gfx_canvas_pixels(argv[1], &cw, &ch);
    if (!px) return vm_set_error(vm, E_TYPE, "present needs a canvas, not %s", type_name(argv[1]));
    if (cw != w->w || ch != w->h) return vm_set_error(vm, E_VALUE, "canvas is %dx%d but the window is %dx%d", cw, ch, w->w, w->h);
    ANativeWindow *s = sp_android_app->window;
    ANativeWindow_Buffer b;
    if (!s || ANativeWindow_lock(s, &b, NULL) != 0) return 0;
    for (int y = 0; y < b.height; y++) {
        uint32_t *to = (uint32_t *)b.bits + (size_t)y * (size_t)b.stride;
        const int cy = y - w->oy;
        int x = 0;
        if (cy >= 0 && cy < ch) {
            const uint32_t *from = px + (size_t)cy * (size_t)cw;
            for (; x < w->ox && x < b.width; x++) to[x] = 0xff000000U;
            for (int cx = 0; cx < cw && x < b.width; cx++, x++) {
                const uint32_t p = from[cx];   /* 0xAARRGGBB here, R G B A in memory there */
                to[x] = 0xff000000U | (p & 0x0000ff00U) | ((p >> 16) & 0xffU) | ((p & 0xffU) << 16);
            }
        }
        for (; x < b.width; x++) to[x] = 0xff000000U;
    }
    (void)ANativeWindow_unlockAndPost(s);
    return 0;
}

static int am_resize(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    AWin *w = self_win(vm, argv[0]);
    if (!w) return 1;
    if (argv[1].type != T_INT || argv[2].type != T_INT || argv[1].as.i < 1 || argv[2].as.i < 1 || argv[1].as.i > 16384 || argv[2].as.i > 16384)
        return vm_set_error(vm, E_VALUE, "window size out of range");
    w->w = (int)argv[1].as.i;
    w->h = (int)argv[2].as.i;
    layout(w);
    return 0;
}

/* a phone has no title bar, pointer shape, or window to move; the clipboard is not wired yet */
static int am_ignore(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)vm; (void)argc; (void)argv; (void)ret;
    return 0;
}
static int am_clipboard(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)argv;
    *ret = v_obj(T_STRING, vm_new_string(vm, "", 0));
    return 0;
}
static int am_close(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)vm; (void)argc; (void)ret;
    AWin *w = (AWin *)((SNativeObj *)argv[0].as.o)->data;
    w->open = 0;
    if (cur == w) cur = NULL;
    return 0;
}
static void awin_release(void *self) { if (cur == (AWin *)self) cur = NULL; }

static const NativeDesc awin_methods[] = {
    {"poll", 2, 2, am_poll}, {"present", 2, 2, am_present}, {"set_title", 2, 2, am_ignore},
    {"resize", 3, 3, am_resize}, {"set_raw", 2, 2, am_ignore}, {"set_cursor", 2, 2, am_ignore}, {"ctl", 2, 5, am_ignore}, {"set_clipboard", 2, 2, am_ignore},
    {"get_clipboard", 1, 1, am_clipboard}, {"close", 1, 1, am_close}, {NULL, 0, 0, NULL}};
static const NativeClass awin_class = {"android_window", awin_methods, awin_release, NULL};

/* open(w, h, title) -> window */
static int a_open(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (!(vm->caps & CAP_WINDOW) || vm->deterministic)
        return vm_set_error(vm, E_PERM, "windows are not permitted (run with --allow-window; never available with --deterministic)");
    if (argv[0].type != T_INT || argv[1].type != T_INT) return vm_set_error(vm, E_TYPE, "width and height must be ints");
    const int64_t W = argv[0].as.i, H = argv[1].as.i;
    if (W < 1 || H < 1 || W > 16384 || H > 16384) return vm_set_error(vm, E_VALUE, "window size out of range");
    if (!sp_android_app) return vm_set_error(vm, E_RUNTIME, "windows are only available inside the app");
    SNativeObj *o = vm_new_native_obj(vm, &awin_class, sizeof(AWin));
    AWin *w = (AWin *)o->data;
    memset(w, 0, sizeof *w);
    w->w = (int)W;
    w->h = (int)H;
    w->primary = -1;
    w->open = 1;
    w->vm = vm;
    cur = w;
    *ret = v_obj(T_NATIVE, o);
    sp_android_app->onAppCmd = on_cmd;
    sp_android_app->onInputEvent = on_input;
    while (!sp_android_app->window && !sp_android_app->destroyRequested) pump(250);
    layout(w);
    return 0;
}

const NativeDesc lib_android_fns[] = {{"open", 3, 3, a_open}, {NULL, 0, 0, NULL}};
#endif
