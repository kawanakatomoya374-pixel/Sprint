/* x11_ctl.inc: what a game wants of its window beyond a frame and a title: part of lib_x11.c. Functions of libX11 that nothing else uses are
 * looked up when they are needed; one that is missing makes the request do nothing.
 * ctl(what, ...):  limits(resizable, least w, least h)  border(on)  full(on)  mini()  maxi()  restore()  flash()  state() -> bits: 1 minimized,
 * 2 maximized, 4 full screen  pos() -> [x, y]  move(x, y)  fit(w, h): frames have this size from now on  icon(canvas)  grab(on)  relative(on)
 * warp(x, y)  screen() -> [[name, x, y, w, h, [[w, h], ...]], ...]  image(canvas, x, y): the pointer  key(code) -> its name  sleep(on)
 * dropped(path) -> the bytes of a file that was dropped on the window, nil for any other */
#include <sys/stat.h>
#define XFN(name, ret, ...) ret (*name)(__VA_ARGS__) = NULL; do { void *s_ = dlsym(w->lib, #name); if (s_) memcpy(&name, &s_, sizeof s_); } while (0)

static XID x_root(const XWin *w) { return w->x.XRootWindow(w->dpy, w->x.XDefaultScreen(w->dpy)); }
static XID atom(const XWin *w, const char *name) { return w->x.XInternAtom(w->dpy, name, 0); }
/* the longs of a property; the caller frees them with XFree */
static unsigned long *prop_longs(XWin *w, XID win, const char *name, unsigned long *n) {
    XID type = 0;
    int fmt = 0;
    unsigned long after = 0;
    unsigned char *data = NULL;
    *n = 0;
    if (w->x.XGetWindowProperty(w->dpy, win, atom(w, name), 0, 1024, 0, 0, &type, &fmt, n, &after, &data) != 0 || !data) return NULL;
    if (fmt != 32 || *n == 0) { (void)w->x.XFree(data); *n = 0; return NULL; }
    return (unsigned long *)(void *)data;
}
static int has_wm(XWin *w) {
    unsigned long n;
    unsigned long *p = prop_longs(w, x_root(w), "_NET_SUPPORTING_WM_CHECK", &n);
    if (p) (void)w->x.XFree(p);
    return p != NULL;
}
static void send_long(XWin *w, XID to, XID about, XID type, const long *v, long mask) {     /* a client message of five longs */
    long e[24];
    const int32_t kind = EV_CLIENT_MESSAGE, fmt = 32;
    const uint64_t dp = (uint64_t)(uintptr_t)w->dpy, ab = about, ty = type;
    memset(e, 0, sizeof e);
    memcpy((char *)e, &kind, 4);
    memcpy((char *)e + 24, &dp, 8);
    memcpy((char *)e + 32, &ab, 8);
    memcpy((char *)e + 40, &ty, 8);
    memcpy((char *)e + 48, &fmt, 4);
    memcpy((char *)e + 56, v, 40);
    (void)w->x.XSendEvent(w->dpy, to, 0, mask, e);
    (void)w->x.XFlush(w->dpy);
}
static void wm_state(XWin *w, int on, const char *a, const char *b) {
    const long v[5] = {on, (long)atom(w, a), b ? (long)atom(w, b) : 0, 1, 0};
    send_long(w, x_root(w), w->win, atom(w, "_NET_WM_STATE"), v, (1L << 19) | (1L << 20));
}
static void screen_size(XWin *w, int *sw, int *sh) {
    XFN(XDisplayWidth, int, void *, int); XFN(XDisplayHeight, int, void *, int);
    const int s = w->x.XDefaultScreen(w->dpy);
    *sw = XDisplayWidth ? XDisplayWidth(w->dpy, s) : 0;
    *sh = XDisplayHeight ? XDisplayHeight(w->dpy, s) : 0;
}
/* how large the window is now */
static void window_size(XWin *w, int *W, int *H) {
    XFN(XGetGeometry, int, void *, XID, XID *, int *, int *, unsigned *, unsigned *, unsigned *, unsigned *);
    XID root;
    int x, y;
    unsigned nw = 0, nh = 0, edge, depth;
    if (XGetGeometry && XGetGeometry(w->dpy, w->win, &root, &x, &y, &nw, &nh, &edge, &depth) && nw && nh) { *W = (int)nw; *H = (int)nh; }
}
/* where the pointer is; 1 if that is in the window */
static int pointer_at(XWin *w, int *x, int *y) {
    XFN(XQueryPointer, int, void *, XID, XID *, XID *, int *, int *, int *, int *, unsigned *);
    XID root, child;
    int rx, ry;
    unsigned mask;
    return XQueryPointer && XQueryPointer(w->dpy, w->win, &root, &child, &rx, &ry, x, y, &mask) && *x >= 0 && *y >= 0 && *x < w->w && *y < w->h;
}
/* does the keyboard go to the window? Without a window manager nobody else would see to that */
static int has_focus(XWin *w) {
    XFN(XGetInputFocus, int, void *, XID *, int *); XFN(XSetInputFocus, int, void *, XID, int, unsigned long);
    XID now = 0;
    int back;
    if (XGetInputFocus) (void)XGetInputFocus(w->dpy, &now, &back);
    if (now != w->win && XSetInputFocus && !has_wm(w)) (void)XSetInputFocus(w->dpy, w->win, 2, 0);
    return now == w->win;
}
static void size_hints(XWin *w) {
    long hints[10];
    int32_t least[2] = {w->least_w > 0 ? w->least_w : 1, w->least_h > 0 ? w->least_h : 1}, most[2] = {32767, 32767};
    uint64_t flags = 16 | 32;   /* PMinSize | PMaxSize */
    if (!w->loose && !w->full) { least[0] = most[0] = w->w; least[1] = most[1] = w->h; }
    memset(hints, 0, sizeof hints);
    memcpy((char *)hints, &flags, 8);
    memcpy((char *)hints + 24, least, 8);
    memcpy((char *)hints + 32, most, 8);
    w->x.XSetWMNormalHints(w->dpy, w->win, hints);
}
static XID no_pointer(XWin *w) {
    XFN(XCreateBitmapFromData, XID, void *, XID, const char *, unsigned, unsigned);
    XFN(XCreatePixmapCursor, XID, void *, XID, XID, void *, void *, unsigned, unsigned);
    XFN(XFreePixmap, int, void *, XID);
    if (!XCreateBitmapFromData || !XCreatePixmapCursor || !XFreePixmap) return w->x.XCreateFontCursor(w->dpy, 68);
    const char zero[1] = {0};
    char col[2][16];
    memset(col, 0, sizeof col);
    const XID p = XCreateBitmapFromData(w->dpy, w->win, zero, 1, 1), c = XCreatePixmapCursor(w->dpy, p, p, col[0], col[1], 0, 0);
    (void)XFreePixmap(w->dpy, p);
    return c;
}
static void show_pointer(XWin *w) {
    if (w->relative) {
        if (!w->hidden) w->hidden = no_pointer(w);
        (void)w->x.XDefineCursor(w->dpy, w->win, w->hidden);
    } else if (w->picture) (void)w->x.XDefineCursor(w->dpy, w->win, w->picture);
    else if (w->cur[w->cur_id]) (void)w->x.XDefineCursor(w->dpy, w->win, w->cur[w->cur_id]);
    (void)w->x.XFlush(w->dpy);
}
/* a pointer of the canvas's pixels: libXcursor makes it */
static XID picture_pointer(XWin *w, const Canvas *c, int hx, int hy) {
    typedef struct { uint32_t version, size, width, height, xhot, yhot, delay; uint32_t *pixels; } Image;
    void *lib = dlopen("libXcursor.so.1", RTLD_NOW | RTLD_LOCAL);       /* stays loaded: it remembers the display */
    Image *(*make)(int, int) = NULL;
    void (*drop)(Image *) = NULL;
    XID (*load)(void *, const Image *) = NULL;
    if (!lib) return 0;
    void *s = dlsym(lib, "XcursorImageCreate");
    if (s) memcpy(&make, &s, sizeof s);
    s = dlsym(lib, "XcursorImageDestroy");
    if (s) memcpy(&drop, &s, sizeof s);
    s = dlsym(lib, "XcursorImageLoadCursor");
    if (s) memcpy(&load, &s, sizeof s);
    if (!make || !drop || !load) return 0;
    Image *im = make(c->w, c->h);
    if (!im) return 0;
    im->xhot = (uint32_t)hx;
    im->yhot = (uint32_t)hy;
    for (size_t i = 0; i < (size_t)c->w * (size_t)c->h; i++) {
        const uint32_t p = c->px[i], a = p >> 24;
        im->pixels[i] = a << 24 | ((p >> 16 & 255) * a / 255) << 16 | ((p >> 8 & 255) * a / 255) << 8 | (p & 255) * a / 255;
    }
    const XID r = load(w->dpy, im);
    drop(im);
    return r;
}
static void grab_pointer(XWin *w) {
    XFN(XGrabPointer, int, void *, XID, int, unsigned, int, int, XID, XID, XID);
    XFN(XUngrabPointer, int, void *, XID);
    if (!XGrabPointer || !XUngrabPointer) return;
    if (w->grab || w->relative) (void)XGrabPointer(w->dpy, w->win, 1, (1U << 2) | (1U << 3) | (1U << 6), 1, 1, w->win, 0, 0);
    else (void)XUngrabPointer(w->dpy, 0);
    (void)w->x.XFlush(w->dpy);
}
static void warp(XWin *w, int x, int y) {
    XFN(XWarpPointer, int, void *, XID, XID, int, int, unsigned, unsigned, int, int);
    if (XWarpPointer) (void)XWarpPointer(w->dpy, 0, w->win, 0, 0, 0, 0, x, y);
    (void)w->x.XFlush(w->dpy);
}
static void set_position(VM *vm, STable *t, const char *k, int v) { set_int(vm, t, k, v); }

/* ---- files dropped on the window (XDND, version 5) ---- */
static int hex_of(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static void drop_paths(VM *vm, XWin *w, const char *s, size_t n, SArray *out) {     /* lines of file://host/path, bytes as %xx */
    for (size_t i = 0; i < n;) {
        size_t e = i;
        while (e < n && s[e] != '\n' && s[e] != '\r') e++;
        if (e - i > 7 && memcmp(s + i, "file://", 7) == 0) {
            size_t k = i + 7, m = 0;
            while (k < e && s[k] != '/') k++;
            char *p = malloc(e - k + 1);
            if (!p) return;
            for (; k < e; k++) {
                if (s[k] == '%' && k + 2 < e + 0 + 1 && k + 2 <= e - 1 && hex_of(s[k + 1]) >= 0 && hex_of(s[k + 2]) >= 0) { p[m++] = (char)(hex_of(s[k + 1]) * 16 + hex_of(s[k + 2])); k += 2; }
                else p[m++] = s[k];
            }
            p[m] = 0;
            struct stat st;
            char **more = realloc(w->dropped, (size_t)(w->ndropped + 1) * sizeof *more);
            if (!more) { free(p); return; }
            w->dropped = more;
            w->dropped[w->ndropped++] = p;
            STable *t = new_event(vm, out, "drop");
            set_str(vm, t, "path", p, m);
            table_set_str(vm, t, "directory", 9, v_bool(stat(p, &st) == 0 && S_ISDIR(st.st_mode)));
        }
        i = e + 1;
    }
}
static void drag_message(XWin *w, const long *e) {
    const XID kind = ev_u64(e, 40), from = ev_u64(e, 56);
    if (kind == atom(w, "XdndPosition")) {
        const long v[5] = {(long)w->win, 1, 0, 0, (long)atom(w, "XdndActionCopy")};
        send_long(w, from, from, atom(w, "XdndStatus"), v, 0);
    } else if (kind == atom(w, "XdndDrop")) {
        w->drag_from = from;
        (void)w->x.XConvertSelection(w->dpy, atom(w, "XdndSelection"), atom(w, "text/uri-list"), atom(w, "SPRINT_DROP"), w->win, ev_u64(e, 72));
        (void)w->x.XFlush(w->dpy);
    }
}
static void drag_data(VM *vm, XWin *w, const long *e, SArray *out) {
    const XID prop = ev_u64(e, 56);
    if (!w->drag_from || ev_u64(e, 40) != atom(w, "XdndSelection")) return;
    XID type = 0;
    int fmt = 0;
    unsigned long n = 0, after = 0;
    unsigned char *data = NULL;
    if (prop && w->x.XGetWindowProperty(w->dpy, w->win, prop, 0, 1 << 20, 1, 0, &type, &fmt, &n, &after, &data) == 0 && data) {
        if (fmt == 8) drop_paths(vm, w, (const char *)data, (size_t)n, out);
        (void)w->x.XFree(data);
    }
    const long v[5] = {(long)w->win, 1, (long)atom(w, "XdndActionCopy"), 0, 0};
    send_long(w, w->drag_from, w->drag_from, atom(w, "XdndFinished"), v, 0);
    w->drag_from = 0;
}

static int ctl_int(VM *vm, SpValue v, int *out) {
    if (v.type == T_BOOL || v.type == T_NIL) { *out = sp_truthy(v); return 0; }
    if (v.type != T_INT || v.as.i < -100000 || v.as.i > 100000) return vm_set_error(vm, E_TYPE, "expected an int, not %s", type_name(v));
    *out = (int)v.as.i;
    return 0;
}
static SpValue pair(VM *vm, int a, int b) {
    SArray *r = vm_new_array(vm, 2);
    (void)array_push(vm, r, v_int(a));
    (void)array_push(vm, r, v_int(b));
    return v_obj(T_ARRAY, r);
}
static int xm_ctl(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    XWin *w = self_win(vm, argv[0], 1);
    if (!w) return 1;
    if (argv[1].type != T_STRING) return vm_set_error(vm, E_TYPE, "ctl needs the name of a request");
    const char *what = AS_STR(argv[1])->dp;
    int v[3] = {0, 0, 0};
    const Canvas *c = argc > 2 ? canvas_peek(argv[2]) : NULL;
    if (!strcmp(what, "dropped")) {
        if (argc < 3 || argv[2].type != T_STRING) return 0;
        for (int i = 0; i < w->ndropped; i++) if (!strcmp(w->dropped[i], AS_STR(argv[2])->dp)) {
            FILE *f = fopen(w->dropped[i], "rb");
            if (!f) return 0;
            long n = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
            rewind(f);
            if (n >= 0) {
                *ret = typed_u8_new_nz(vm, (size_t)n);
                if (ret->type == T_NATIVE && fread(typed_u8_data(*ret), 1, (size_t)n, f) != (size_t)n) *ret = v_nil();
            }
            (void)fclose(f);
            return 0;
        }
        return 0;
    }
    for (int i = c ? 3 : 2, k = 0; i < argc && k < 3; i++, k++) if (ctl_int(vm, argv[i], &v[k])) return 1;
    if (!strcmp(what, "gl")) {      /* gl(frames wait for the screen): 0 = there is no OpenGL, 1 = it draws, 2 = and frames wait */
        const int ok = gl_open(w);
        *ret = v_int(ok ? 1 + (gl_interval(w, v[0]) && v[0]) : 0);
    } else if (!strcmp(what, "nogl")) gl_close(w);
    else if (!strcmp(what, "limits")) { w->loose = v[0]; w->least_w = v[1]; w->least_h = v[2]; size_hints(w); }
    else if (!strcmp(what, "border")) {
        const unsigned long h[5] = {2, 0, v[0] ? 1 : 0, 0, 0};
        const XID a = atom(w, "_MOTIF_WM_HINTS");
        (void)w->x.XChangeProperty(w->dpy, w->win, a, a, 32, 0, (const unsigned char *)h, 5);
    } else if (!strcmp(what, "full")) {
        XFN(XMoveResizeWindow, int, void *, XID, int, int, unsigned, unsigned);
        XFN(XRaiseWindow, int, void *, XID);
        w->full = v[0];
        size_hints(w);
        if (has_wm(w)) wm_state(w, v[0], "_NET_WM_STATE_FULLSCREEN", NULL);
        else if (v[0] && XMoveResizeWindow) {
            int sw, sh;
            screen_size(w, &sw, &sh);
            (void)XMoveResizeWindow(w->dpy, w->win, 0, 0, (unsigned)sw, (unsigned)sh);
            if (XRaiseWindow) (void)XRaiseWindow(w->dpy, w->win);
        }
    } else if (!strcmp(what, "mini")) {
        XFN(XIconifyWindow, int, void *, XID, int);
        if (XIconifyWindow) (void)XIconifyWindow(w->dpy, w->win, w->x.XDefaultScreen(w->dpy));
    } else if (!strcmp(what, "maxi")) wm_state(w, 1, "_NET_WM_STATE_MAXIMIZED_VERT", "_NET_WM_STATE_MAXIMIZED_HORZ");
    else if (!strcmp(what, "restore")) {
        const long go[5] = {1, 0, 0, 0, 0};
        wm_state(w, 0, "_NET_WM_STATE_MAXIMIZED_VERT", "_NET_WM_STATE_MAXIMIZED_HORZ");
        (void)w->x.XMapWindow(w->dpy, w->win);
        send_long(w, x_root(w), w->win, atom(w, "_NET_ACTIVE_WINDOW"), go, (1L << 19) | (1L << 20));
    } else if (!strcmp(what, "flash")) wm_state(w, 1, "_NET_WM_STATE_DEMANDS_ATTENTION", NULL);
    else if (!strcmp(what, "state")) {
        unsigned long n;
        int bits = 0;
        unsigned long *p = prop_longs(w, w->win, "_NET_WM_STATE", &n);
        const XID hid = atom(w, "_NET_WM_STATE_HIDDEN"), mv = atom(w, "_NET_WM_STATE_MAXIMIZED_VERT"), fs = atom(w, "_NET_WM_STATE_FULLSCREEN");
        for (unsigned long i = 0; i < n; i++) bits |= p[i] == hid ? 1 : p[i] == mv ? 2 : p[i] == fs ? 4 : 0;
        if (p) (void)w->x.XFree(p);
        *ret = v_int(bits);
    } else if (!strcmp(what, "pos")) {
        XFN(XTranslateCoordinates, int, void *, XID, XID, int, int, int *, int *, XID *);
        int x = 0, y = 0;
        XID child = 0;
        if (XTranslateCoordinates) (void)XTranslateCoordinates(w->dpy, w->win, x_root(w), 0, 0, &x, &y, &child);
        *ret = pair(vm, x, y);
    } else if (!strcmp(what, "move")) {
        XFN(XMoveWindow, int, void *, XID, int, int);
        if (XMoveWindow) (void)XMoveWindow(w->dpy, w->win, v[0], v[1]);
    } else if (!strcmp(what, "fit")) {
        if (v[0] < 1 || v[1] < 1) return vm_set_error(vm, E_VALUE, "window size out of range");
        frame_free(w);
        if (!frame_alloc(w, v[0], v[1])) { win_free(w); return vm_set_error(vm, E_MEMORY, "out of memory"); }
    } else if (!strcmp(what, "icon")) {
        if (!c) return vm_set_error(vm, E_TYPE, "icon needs a canvas");
        const size_t n = (size_t)c->w * (size_t)c->h;
        unsigned long *p = malloc((n + 2) * sizeof *p);
        if (!p || n > 1 << 18) { free(p); return 0; }
        p[0] = (unsigned long)c->w;
        p[1] = (unsigned long)c->h;
        for (size_t i = 0; i < n; i++) p[i + 2] = c->px[i];
        (void)w->x.XChangeProperty(w->dpy, w->win, atom(w, "_NET_WM_ICON"), 6 /* XA_CARDINAL */, 32, 0, (const unsigned char *)p, (int)(n + 2));
        free(p);
    } else if (!strcmp(what, "grab")) { w->grab = v[0]; grab_pointer(w); }
    else if (!strcmp(what, "relative")) {
        w->relative = v[0];
        grab_pointer(w);
        show_pointer(w);
        if (v[0]) { w->rel_x = w->w / 2; w->rel_y = w->h / 2; warp(w, w->rel_x, w->rel_y); }
    } else if (!strcmp(what, "warp")) warp(w, v[0], v[1]);
    else if (!strcmp(what, "image")) {
        const XID old = w->picture;
        w->picture = c ? picture_pointer(w, c, v[0], v[1]) : 0;
        show_pointer(w);
        if (old) (void)w->x.XFreeCursor(w->dpy, old);
    } else if (!strcmp(what, "screen")) {
        int sw, sh;
        screen_size(w, &sw, &sh);
        SArray *all = vm_new_array(vm, 1);
        *ret = v_obj(T_ARRAY, all);
        SArray *one = vm_new_array(vm, 6);
        (void)array_push(vm, all, v_obj(T_ARRAY, one));
        (void)array_push(vm, one, vstr(vm, "screen", 6));
        const int f[4] = {0, 0, sw, sh};
        for (int i = 0; i < 4; i++) (void)array_push(vm, one, v_int(f[i]));
        SArray *modes = vm_new_array(vm, 1);
        (void)array_push(vm, one, v_obj(T_ARRAY, modes));
        (void)array_push(vm, modes, pair(vm, sw, sh));
    } else if (!strcmp(what, "key")) {
        long e[24];
        char tmp[8], one[8];
        const int32_t code = v[0], type = EV_KEY_PRESS;
        const uint64_t dp = (uint64_t)(uintptr_t)w->dpy;
        XID ks = 0;
        memset(e, 0, sizeof e);
        memcpy((char *)e, &type, 4);
        memcpy((char *)e + 24, &dp, 8);
        memcpy((char *)e + 84, &code, 4);
        (void)w->x.XLookupString(e, tmp, (int)sizeof tmp, &ks, NULL);
        const char *name = raw_name(ks, one);
        *ret = vstr(vm, name, strlen(name));
    } else if (!strcmp(what, "sleep")) {
        XFN(XSetScreenSaver, int, void *, int, int, int, int);
        XFN(XResetScreenSaver, int, void *);
        if (XSetScreenSaver && !v[0]) (void)XSetScreenSaver(w->dpy, 0, 0, 0, 0);
        else if (XSetScreenSaver) (void)XSetScreenSaver(w->dpy, -1, -1, 0, 0);
        if (XResetScreenSaver) (void)XResetScreenSaver(w->dpy);
    } else return vm_set_error(vm, E_VALUE, "unknown request '%s'", what);
    (void)w->x.XFlush(w->dpy);
    return 0;
}
