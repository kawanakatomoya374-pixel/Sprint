/* An OpenGL context for a Win32 window (included by lib_win32.c), as glx.inc makes one for X11. opengl32.dll is loaded at run time. */
typedef struct Wgl {
    HMODULE lib;
    HGLRC (WINAPI *wglCreateContext)(HDC);
    BOOL (WINAPI *wglDeleteContext)(HGLRC);
    BOOL (WINAPI *wglMakeCurrent)(HDC, HGLRC);
    PROC (WINAPI *wglGetProcAddress)(LPCSTR);
} Wgl;
static Wgl wgl;
static void *gl_proc(void *self, const char *name) {
    (void)self;
    void *p = NULL;
    PROC f = wgl.wglGetProcAddress(name);
    memcpy(&p, &f, sizeof f);
    if ((uintptr_t)p + 1 > 4) return p;      /* (some drivers say -1, 1, 2 or 3 for "no") */
    FARPROC g = GetProcAddress(wgl.lib, name);      /* what OpenGL 1.1 had is in the library itself */
    memcpy(&p, &g, sizeof g);
    return p;
}
static void gl_swap(void *self) { (void)SwapBuffers(((W32 *)self)->dc); }
static void gl_size(void *self, int *W, int *H) {
    RECT r;
    if (GetClientRect(((W32 *)self)->hwnd, &r) && r.right > 0 && r.bottom > 0) { *W = (int)r.right; *H = (int)r.bottom; }
}
static void gl_close(W32 *w) {
    if (!w->ctx) return;
    gpu_stop();
    (void)wgl.wglMakeCurrent(NULL, NULL);
    (void)wgl.wglDeleteContext(w->ctx);
    w->ctx = NULL;
}
static int gl_interval(int n) {
    BOOL (WINAPI *set)(int) = NULL;
    void *f = gl_proc(NULL, "wglSwapIntervalEXT");
    if (!f) return 0;
    memcpy(&set, &f, sizeof f);
    return set(n) || (n < 0 && set(1));
}
static int gl_open(W32 *w) {
    const char *off = getenv("SPRINT_GPU");
    if (w->ctx) return 1;
    if (off && off[0] == '0') return 0;
    if (!wgl.lib) {
        wgl.lib = LoadLibraryW(L"opengl32.dll");
        if (!wgl.lib) return 0;
#define LOADG(n) do { FARPROC f_ = GetProcAddress(wgl.lib, #n); memcpy(&wgl.n, &f_, sizeof f_); } while (0)
        LOADG(wglCreateContext); LOADG(wglDeleteContext); LOADG(wglMakeCurrent); LOADG(wglGetProcAddress);
#undef LOADG
    }
    if (!wgl.wglCreateContext || !wgl.wglDeleteContext || !wgl.wglMakeCurrent || !wgl.wglGetProcAddress) return 0;
    if (!w->dc) {      /* a window's pixel format can be chosen only once */
        PIXELFORMATDESCRIPTOR d;
        memset(&d, 0, sizeof d);
        d.nSize = sizeof d; d.nVersion = 1; d.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER; d.iPixelType = PFD_TYPE_RGBA; d.cColorBits = 24;
        HDC dc = GetDC(w->hwnd);
        const int k = dc ? ChoosePixelFormat(dc, &d) : 0;
        if (!k || !SetPixelFormat(dc, k, &d)) return 0;
        w->dc = dc;
    }
    /* a context of the old kind is needed to ask for one of the new */
    HGLRC old = wgl.wglCreateContext(w->dc);
    if (!old) return 0;
    if (!wgl.wglMakeCurrent(w->dc, old)) { (void)wgl.wglDeleteContext(old); return 0; }
    HGLRC (WINAPI *make)(HDC, HGLRC, const int *) = NULL;
    void *f = gl_proc(NULL, "wglCreateContextAttribsARB");
    if (f) memcpy(&make, &f, sizeof f);
    static const int want[] = {0x2091, 3, 0x2092, 3, 0x9126, 1, 0};      /* version 3.3, core profile */
    w->ctx = make ? make(w->dc, NULL, want) : NULL;
    const GlHost h = {w, gl_proc, gl_swap, gl_size};
    const int ok = w->ctx && wgl.wglMakeCurrent(w->dc, w->ctx) && gpu_start(&h);
    if (!ok) (void)wgl.wglMakeCurrent(NULL, NULL);
    (void)wgl.wglDeleteContext(old);
    if (!ok && w->ctx) { (void)wgl.wglDeleteContext(w->ctx); w->ctx = NULL; }
    return ok;
}
