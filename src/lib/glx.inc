/* An OpenGL context for an X11 window (included by lib_x11.c): libGL is loaded at run time, like libX11. The window keeps the visual it was
 * made with; a frame buffer configuration of that visual with two buffers is all that is asked for, for what is drawn is only copied there. */
typedef struct Glx {
    void *(*glXGetProcAddressARB)(const unsigned char *);
    void **(*glXGetFBConfigs)(void *, int, int *);
    int (*glXGetFBConfigAttrib)(void *, void *, int, int *);
    int (*glXMakeCurrent)(void *, XID, void *);
    void (*glXSwapBuffers)(void *, XID);
    void (*glXDestroyContext)(void *, void *);
    const char *(*glXQueryExtensionsString)(void *, int);
} Glx;
static void *gl_proc(void *self, const char *name) { return ((XWin *)self)->glx->glXGetProcAddressARB((const unsigned char *)name); }
static void gl_swap(void *self) { XWin *w = self; w->glx->glXSwapBuffers(w->dpy, w->win); }
static void gl_size(void *self, int *W, int *H) { *W = ((XWin *)self)->w; *H = ((XWin *)self)->h; }
static void gl_close(XWin *w) {
    if (!w->ctx) return;
    gpu_stop();
    (void)w->glx->glXMakeCurrent(w->dpy, 0, NULL);
    w->glx->glXDestroyContext(w->dpy, w->ctx);
    w->ctx = NULL;
}
/* how many screen refreshes a frame waits for (0: none, -1: one, unless it is late): 1 = the driver takes it */
static int gl_interval(XWin *w, int n) {
    const char *ext = w->glx->glXQueryExtensionsString(w->dpy, w->x.XDefaultScreen(w->dpy));
    if (!ext) return 0;
    void *f = NULL;
    if (n < 0 && !strstr(ext, "GLX_EXT_swap_control_tear")) n = 1;
    if (strstr(ext, "GLX_EXT_swap_control") && (f = gl_proc(w, "glXSwapIntervalEXT")) != NULL) {
        void (*set)(void *, XID, int);
        memcpy(&set, &f, sizeof f);
        set(w->dpy, w->win, n);
        return 1;
    }
    if (n < 0) n = 1;
    if ((strstr(ext, "GLX_MESA_swap_control") && (f = gl_proc(w, "glXSwapIntervalMESA")) != NULL) || (n && strstr(ext, "GLX_SGI_swap_control") && (f = gl_proc(w, "glXSwapIntervalSGI")) != NULL)) {
        int (*set)(int);
        memcpy(&set, &f, sizeof f);
        return set(n) == 0;
    }
    return 0;
}
static int gl_open(XWin *w) {
    static Glx api;
    static int state;       /* 1: loaded, -1: not there. It stays loaded: it leaves hooks in the display */
    const char *off = getenv("SPRINT_GPU");
    if (w->ctx) return 1;
    if (off && off[0] == '0') return 0;
    if (state == 0) {
        void *lib = dlopen("libGL.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!lib) lib = dlopen("libGLX.so.0", RTLD_NOW | RTLD_LOCAL);
        state = lib ? 1 : -1;
#define LOADG(n) do { void *s_ = lib ? dlsym(lib, #n) : NULL; if (s_) memcpy(&api.n, &s_, sizeof s_); else state = -1; } while (0)
        LOADG(glXGetProcAddressARB); LOADG(glXGetFBConfigs); LOADG(glXGetFBConfigAttrib); LOADG(glXMakeCurrent); LOADG(glXSwapBuffers); LOADG(glXDestroyContext); LOADG(glXQueryExtensionsString);
#undef LOADG
    }
    if (state < 0 || !w->x.XSync) return 0;
    w->glx = &api;
    uint64_t vid = 0;
    memcpy(&vid, (const char *)w->vis + 8, 8);      /* Visual.visualid */
    int n = 0, best = 1 << 30;
    void *cfg = NULL;
    const int before = x_errors, scr = w->x.XDefaultScreen(w->dpy);
    void **all = api.glXGetFBConfigs(w->dpy, scr, &n);
    for (int i = 0; all && i < n; i++) {
        int id = 0, two = 0, deep = 0, st = 0, many = 0;
        (void)api.glXGetFBConfigAttrib(w->dpy, all[i], 0x800B, &id); (void)api.glXGetFBConfigAttrib(w->dpy, all[i], 5, &two);
        (void)api.glXGetFBConfigAttrib(w->dpy, all[i], 12, &deep); (void)api.glXGetFBConfigAttrib(w->dpy, all[i], 13, &st); (void)api.glXGetFBConfigAttrib(w->dpy, all[i], 100001, &many);
        if ((uint64_t)id != vid || !two) continue;
        if (deep + st + many * 100 < best) { best = deep + st + many * 100; cfg = all[i]; }
    }
    if (all) (void)w->x.XFree(all);
    void *f = cfg ? api.glXGetProcAddressARB((const unsigned char *)"glXCreateContextAttribsARB") : NULL;
    const char *ext = api.glXQueryExtensionsString(w->dpy, scr);
    if (!f || !ext || !strstr(ext, "GLX_ARB_create_context")) return 0;
    void *(*make)(void *, void *, void *, int, const int *);
    memcpy(&make, &f, sizeof f);
    static const int want[] = {0x2091, 3, 0x2092, 3, 0x9126, 1, 0};      /* version 3.3, core profile */
    w->ctx = make(w->dpy, cfg, NULL, 1, want);
    (void)w->x.XSync(w->dpy, 0);
    if (!w->ctx || x_errors != before) { if (w->ctx) api.glXDestroyContext(w->dpy, w->ctx); w->ctx = NULL; return 0; }
    const GlHost h = {w, gl_proc, gl_swap, gl_size};
    if (!api.glXMakeCurrent(w->dpy, w->win, w->ctx) || !gpu_start(&h)) {
        (void)api.glXMakeCurrent(w->dpy, 0, NULL);
        api.glXDestroyContext(w->dpy, w->ctx);
        w->ctx = NULL;
        return 0;
    }
    return 1;
}
