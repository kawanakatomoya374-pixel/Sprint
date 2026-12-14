/* sp-wlegl: a Wayland EGL test client for sp-wlcomp: an xdg_toplevel with a wl_egl_window, an EGL (Wayland platform) GLES2 context that clears to a colour
   (left half red by scissor, right half green) and draws a blue triangle, swaps several frames, prints WLEGL lines and WLEGL PASS.
   Mesa's Wayland platform presents through wl_shm when it renders in software (LIBGL_ALWAYS_SOFTWARE=1) and through linux-dmabuf / wl_drm otherwise. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <execinfo.h>
#include <ucontext.h>
#include <wayland-client.h>
#include <wayland-egl.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include "xdg-shell-client-protocol.h"

static struct wl_compositor *comp; static struct xdg_wm_base *wm; static int configured;
static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t v) {
    if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
    else if (!strcmp(iface, "xdg_wm_base")) wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
}
static void reg_remove(void *d, struct wl_registry *r, uint32_t name) {}
static const struct wl_registry_listener reg_l = { reg_global, reg_remove };
static void wm_ping(void *d, struct xdg_wm_base *w, uint32_t s) { xdg_wm_base_pong(w, s); }
static const struct xdg_wm_base_listener wm_l = { wm_ping };
static void xs_conf(void *d, struct xdg_surface *x, uint32_t serial) { xdg_surface_ack_configure(x, serial); configured = 1; }
static const struct xdg_surface_listener xs_l = { xs_conf };
static void top_conf(void *d, struct xdg_toplevel *t, int32_t w, int32_t h, struct wl_array *s) {}
static void top_close(void *d, struct xdg_toplevel *t) {}
static const struct xdg_toplevel_listener top_l = { top_conf, top_close };

#include <dlfcn.h>
static void *g_ew;
/* interposer: Mesa calls wl_proxy_create_wrapper through the PLT; log what it passes (WLEGL_TRACE=1) */
struct wl_proxy; void *wl_proxy_create_wrapper(void *proxy) {
    static void *(*real)(void *);
    if (!real) real = (void *(*)(void *))dlsym(RTLD_NEXT, "wl_proxy_create_wrapper");
    if (getenv("WLEGL_TRACE")) { char b[200]; int n = snprintf(b, sizeof b, "WLEGL wrapper(%p) from %p ew %p [ew+0x38]=%p [ew]=%p\n", proxy, __builtin_return_address(0), g_ew, g_ew ? *(void **)((char *)g_ew + 56) : NULL, g_ew ? *(void **)g_ew : NULL); (void)!write(1, b, n); }
    if (getenv("WLEGL_TRACE")) {            /* the code of the caller (libEGL_mesa 25.2.8 on Ubuntu 24.04): the instructions before the call that loads window->surface */
        unsigned char *c = (unsigned char *)__builtin_return_address(0) - 0x32564 + 0x2dab0; char b[200]; int n = 0;
        if ((unsigned long)__builtin_return_address(0) % 4096 == 0x564) { n = snprintf(b, sizeof b, "WLEGL code:"); for (int i = 0; i < 32; i++) n += snprintf(b + n, sizeof b - n, " %02x", c[i]); n += snprintf(b + n, sizeof b - n, "\n"); (void)!write(1, b, n); }
    }
    return real(proxy);
}
static void on_segv(int sig, siginfo_t *si, void *uc) {
    ucontext_t *u = uc; char b[160];
    int n = snprintf(b, sizeof b, "WLEGL SIGNAL %d addr %p rip %p\n", sig, si->si_addr, (void *)u->uc_mcontext.gregs[REG_RIP]); (void)!write(1, b, n);
    { greg_t *g = u->uc_mcontext.gregs; int m = snprintf(b, sizeof b, "WLEGL REGS rdi %llx rsi %llx rbx %llx rbp %llx r12 %llx rsp %llx\n", (long long)g[REG_RDI], (long long)g[REG_RSI], (long long)g[REG_RBX], (long long)g[REG_RBP], (long long)g[REG_R12], (long long)g[REG_RSP]); (void)!write(1, b, m);
      unsigned long long *sp = (unsigned long long *)g[REG_RSP];
      for (int i = 0; i < 64; i++) { m = snprintf(b, sizeof b, "WLEGL STACK %d %llx\n", i, sp[i]); (void)!write(1, b, m); }
      for (int i = 0; i < 24; i++) { unsigned long long v = sp[i]; if (v >= 0x8000500000ULL && v < 0x8000a00000ULL && !(v & 7)) { unsigned long long *q = (unsigned long long *)v;
          m = snprintf(b, sizeof b, "WLEGL MEM %llx: %llx %llx %llx %llx %llx %llx %llx %llx\n", v, q[0], q[1], q[2], q[3], q[4], q[5], q[6], q[7]); (void)!write(1, b, m); } } }
    { int fd = open("/proc/self/maps", 0); char mb[512]; int r; if (fd >= 0) { (void)!write(1, "WLEGL MAPS\n", 11); while ((r = read(fd, mb, sizeof mb)) > 0) (void)!write(1, mb, r); } }
    _exit(139);
}
static GLuint shader(GLenum type, const char *src) { GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, NULL); glCompileShader(s); GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok); if (!ok) { char l[512]; glGetShaderInfoLog(s, 512, NULL, l); printf("WLEGL shader: %s\n", l); exit(1); } return s; }

int main(int argc, char **argv) {
    int w = argc > 1 ? atoi(argv[1]) : 200, h = argc > 2 ? atoi(argv[2]) : 120;
    struct sigaction sa; memset(&sa, 0, sizeof sa); sa.sa_sigaction = on_segv; sa.sa_flags = SA_SIGINFO; sigaction(SIGSEGV, &sa, NULL); sigaction(SIGBUS, &sa, NULL); sigaction(SIGILL, &sa, NULL); sigaction(SIGABRT, &sa, NULL);
    struct wl_display *dpy = wl_display_connect(NULL);
    if (!dpy) { printf("WLEGL connect failed\n"); return 1; }
    struct wl_registry *reg = wl_display_get_registry(dpy); wl_registry_add_listener(reg, &reg_l, NULL); wl_display_roundtrip(dpy);
    if (!comp || !wm) { printf("WLEGL missing globals\n"); return 1; }
    xdg_wm_base_add_listener(wm, &wm_l, NULL);
    struct wl_surface *surf = wl_compositor_create_surface(comp);
    struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf); xdg_surface_add_listener(xs, &xs_l, NULL);
    struct xdg_toplevel *top = xdg_surface_get_toplevel(xs); xdg_toplevel_add_listener(top, &top_l, NULL); xdg_toplevel_set_title(top, "sp-wlegl");
    wl_surface_commit(surf);
    while (!configured) if (wl_display_dispatch(dpy) < 0) { printf("WLEGL dispatch failed\n"); return 1; }

    PFNEGLGETPLATFORMDISPLAYEXTPROC gpd = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay ed = gpd ? gpd(EGL_PLATFORM_WAYLAND_KHR, dpy, NULL) : eglGetDisplay((EGLNativeDisplayType)dpy);
    EGLint maj, min;
    if (ed == EGL_NO_DISPLAY || !eglInitialize(ed, &maj, &min)) { printf("WLEGL eglInitialize failed (0x%x)\n", eglGetError()); return 1; }
    printf("WLEGL EGL %d.%d %s\n", maj, min, eglQueryString(ed, EGL_VENDOR)); fflush(stdout);
    printf("WLEGL step bind\n"); fflush(stdout);
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ca[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
    EGLConfig cfg; EGLint n;
    if (!eglChooseConfig(ed, ca, &cfg, 1, &n) || n < 1) { printf("WLEGL no config (0x%x)\n", eglGetError()); return 1; }
    printf("WLEGL step config %d\n", n); fflush(stdout);
    EGLint xa[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLContext ctx = eglCreateContext(ed, cfg, EGL_NO_CONTEXT, xa);
    printf("WLEGL step context\n"); fflush(stdout);
    struct wl_egl_window *ew = wl_egl_window_create(surf, w, h);
    printf("WLEGL ew %p version %ld surface %p (surf %p) dpy %p\n", (void *)ew, ew ? *(long *)ew : -1, ew ? *(void **)((char *)ew + 56) : NULL, (void *)surf, (void *)dpy); fflush(stdout);
    g_ew = ew;
    EGLSurface es;
    const char *sv = getenv("WLEGL_SURF");           /* 0: eglCreateWindowSurface (default), 1: eglCreatePlatformWindowSurfaceEXT(ew), 2: eglCreatePlatformWindowSurface(&ew) */
    printf("WLEGL surface variant %s\n", sv ? sv : "0"); fflush(stdout);
    if (sv && sv[0] == '1') { PFNEGLCREATEPLATFORMWINDOWSURFACEEXTPROC f = (PFNEGLCREATEPLATFORMWINDOWSURFACEEXTPROC)eglGetProcAddress("eglCreatePlatformWindowSurfaceEXT"); es = f(ed, cfg, ew, NULL); }
    else if (sv && sv[0] == '2') { PFNEGLCREATEPLATFORMWINDOWSURFACEPROC f = (PFNEGLCREATEPLATFORMWINDOWSURFACEPROC)eglGetProcAddress("eglCreatePlatformWindowSurface"); es = f(ed, cfg, &ew, NULL); }
    else es = eglCreateWindowSurface(ed, cfg, (EGLNativeWindowType)ew, NULL);
    printf("WLEGL step surface\n"); fflush(stdout);
    if (ctx == EGL_NO_CONTEXT || es == EGL_NO_SURFACE) { printf("WLEGL context/surface failed (0x%x)\n", eglGetError()); return 1; }
    if (!eglMakeCurrent(ed, es, es, ctx)) { printf("WLEGL make current failed (0x%x)\n", eglGetError()); return 1; }
    printf("WLEGL step made current\n"); fflush(stdout);
    printf("WLEGL GL %s | %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION)); fflush(stdout);
    GLuint vs = shader(GL_VERTEX_SHADER, "attribute vec2 p; void main(){ gl_Position = vec4(p, 0.0, 1.0); }");
    GLuint fs = shader(GL_FRAGMENT_SHADER, "precision mediump float; void main(){ gl_FragColor = vec4(0.0, 0.0, 1.0, 1.0); }");
    GLuint pr = glCreateProgram(); glAttachShader(pr, vs); glAttachShader(pr, fs); glBindAttribLocation(pr, 0, "p"); glLinkProgram(pr); glUseProgram(pr);
    static const GLfloat tri[] = { -0.5f, -0.5f, 0.5f, -0.5f, 0.0f, 0.5f };
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, tri); glEnableVertexAttribArray(0);
    for (int f = 0; f < 6; f++) {
        glViewport(0, 0, w, h);
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, 0, w / 2, h); glClearColor(1, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
        glScissor(w / 2, 0, w - w / 2, h); glClearColor(0, 1, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        if (!eglSwapBuffers(ed, es)) { printf("WLEGL swap %d failed (0x%x)\n", f, eglGetError()); return 1; }
        wl_display_roundtrip(dpy);
        printf("WLEGL frame %d\n", f); fflush(stdout);
    }
    printf("WLEGL PASS %dx%d\n", w, h); fflush(stdout);
    if (getenv("WLEGL_HOLD")) { int n2 = atoi(getenv("WLEGL_HOLD")); while (n2-- > 0) { wl_display_roundtrip(dpy); eglSwapBuffers(ed, es); sleep(1); } }
    return 0;
}
