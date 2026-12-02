/* A GLFW for mc-classic-c that needs no window system: desktop OpenGL through Mesa's EGL on the DRM render node (GBM device, surfaceless context), drawing into a framebuffer object.
 * glfwSwapBuffers reads the picture back (and, with GLSHIM_OUT=file.ppm GLSHIM_FRAMES=n, writes frame n as a PPM and ends the program's main loop). No EGL headers are needed: the libraries are dlopened. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <dlfcn.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <drm/virtgpu_drm.h>
#include "GLFW/glfw3.h"
void *(*shim_getproc)(const char *);
void shim_load_gl(void);
struct GLFWwindow { int w, h, closing, frames; unsigned char keys[512]; unsigned char btn[3]; int cursor_mode; double cx, cy; GLFWkeyfun key; GLFWscrollfun scroll; GLFWmousebuttonfun mouse; GLFWcharfun chr; unsigned char *px; };
static struct GLFWwindow win;
static int (*eglInitialize_)(void *, int *, int *), (*eglBindAPI_)(unsigned), (*eglMakeCurrent_)(void *, void *, void *, void *), (*eglGetError_)(void);
static void *(*eglGetPlatformDisplay_)(unsigned, void *, const intptr_t *), *(*eglCreateContext_)(void *, void *, void *, const int *);
static double t0;
/* the GPU path: the game draws into a GBM window surface; the front buffer is a virtio-gpu resource that the desktop compositor (gpud) samples itself: no read-back, no copy */
static int gpu_mode;
static void *egl_dpy, *egl_win, *gbm_surf, *prev_bo;
static int (*eglSwapBuffers_)(void *, void *);
static void *(*gbm_lock_front)(void *); static void (*gbm_release)(void *, void *);
static uint32_t (*gbm_bo_handle_u32)(void *);
static int drm_fd;
static struct { uint32_t handle, res; } res_cache[16]; static int res_n;
static uint32_t resource_of(uint32_t handle) {
    for (int i = 0; i < res_n; ++i) if (res_cache[i].handle == handle) return res_cache[i].res;
    struct drm_virtgpu_resource_info ri; memset(&ri, 0, sizeof ri); ri.bo_handle = handle;
    if (ioctl(drm_fd, DRM_IOCTL_VIRTGPU_RESOURCE_INFO, &ri) != 0) return 0;
    if (res_n < 16) { res_cache[res_n].handle = handle; res_cache[res_n++].res = ri.res_handle; }
    return ri.res_handle;
}
/* the window of the SprintOS desktop: a shared file mapping (guid shows it and feeds the keyboard and mouse into it). 64-bit fields: 0 magic, 8 width, 16 height, 24 flags (1 mouse captured,
 * 2 closed by the program, 4 closed by the user), 32 frame counter, 40 events written (guid), 48 events read (here); events (4 fields each) from 64; pixels (0x00RRGGBB, top row first) from 16384 */
static volatile int64_t *shared;
static int64_t ring_read;
#define PIX_OFF 16384
static const unsigned short SC[128] = { 0, 256, 49, 50, 51, 52, 53, 54, 55, 56, 57, 48, 45, 61, 259, 258, 81, 87, 69, 82, 84, 89, 85, 73, 79, 80, 91, 93, 257, 341, 65, 83, 68, 70, 71, 72, 74, 75, 76, 59, 39, 96, 340, 92, 90, 88, 67, 86, 66, 78, 77, 44, 46, 47, 344, 332, 342, 32, 280, 290, 291, 292, 293, 294, 295, 296, 297, 298, 299, 282, 281, 327, 328, 329, 333, 324, 325, 326, 334, 321, 322, 323, 320, 330, 0, 0, 0, 300, 301 };
static int scan_key(int code, int ext) {
    if (!ext) return code < 128 ? SC[code] : 0;
    switch (code) { case 0x1C: return 335; case 0x1D: return 345; case 0x35: return 331; case 0x38: return 346; case 0x47: return 268; case 0x48: return 265; case 0x49: return 266; case 0x4B: return 263; case 0x4D: return 262; case 0x4F: return 269; case 0x50: return 264; case 0x51: return 267; case 0x52: return 260; case 0x53: return 261; case 0x5B: return 343; case 0x5C: return 347; case 0x5D: return 348; }
    return 0;
}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
int glfwInit(void) { return 1; }
void glfwTerminate(void) { if (shared) shared[3] |= 2; }
void glfwWindowHint(int h, int v) { (void)h; (void)v; }
GLFWmonitor *glfwGetPrimaryMonitor(void) { return (GLFWmonitor *)1; }
const GLFWvidmode *glfwGetVideoMode(GLFWmonitor *m) { static GLFWvidmode vm = { 854, 480, 8, 8, 8, 60 }; (void)m; return &vm; }
GLFWwindow *glfwCreateWindow(int w, int h, const char *title, GLFWmonitor *m, GLFWwindow *share) {
    (void)m; (void)share;
    if (getenv("GLSHIM_WIN")) { w = 640; h = 360; }
    if (getenv("GLSHIM_W")) w = atoi(getenv("GLSHIM_W"));
    if (getenv("GLSHIM_H")) h = atoi(getenv("GLSHIM_H"));
    const char *node = getenv("GLSHIM_NODE") ? getenv("GLSHIM_NODE") : "/dev/dri/renderD128";
    int fd = open(node, O_RDWR);
    void *gbm = dlopen("libgbm.so.1", RTLD_NOW), *egl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_GLOBAL);
    if (fd < 0 || !gbm || !egl) { fprintf(stderr, "glshim: no render node or Mesa (%s)\n", fd < 0 ? node : dlerror()); return NULL; }
    void *dev = ((void *(*)(int))dlsym(gbm, "gbm_create_device"))(fd);
    eglGetPlatformDisplay_ = dlsym(egl, "eglGetPlatformDisplay"); eglInitialize_ = dlsym(egl, "eglInitialize"); eglBindAPI_ = dlsym(egl, "eglBindAPI");
    eglCreateContext_ = dlsym(egl, "eglCreateContext"); eglMakeCurrent_ = dlsym(egl, "eglMakeCurrent"); eglGetError_ = dlsym(egl, "eglGetError"); shim_getproc = dlsym(egl, "eglGetProcAddress");
    void *dpy = dev ? eglGetPlatformDisplay_(0x31D7, dev, NULL) : NULL;
    int maj, min;
    if (!dpy || !eglInitialize_(dpy, &maj, &min)) { fprintf(stderr, "glshim: eglInitialize failed (0x%x)\n", eglGetError_()); return NULL; }
    eglBindAPI_(0x30A2);                                                    /* EGL_OPENGL_API */
    gpu_mode = getenv("GLSHIM_WIN") && !getenv("GLSHIM_READBACK");
    void *cfg = NULL, *wsurf = NULL;
    if (gpu_mode) {
        int (*chooseconfig)(void *, const int *, void **, int, int *) = dlsym(egl, "eglChooseConfig"), (*getattr)(void *, void *, int, int *) = dlsym(egl, "eglGetConfigAttrib");
        int cattr[] = { 0x3033, 4, 0x3040, 8, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3025, 24, 0x3038 };
        void *cfgs[64]; int n = 0, vis = 0;
        chooseconfig(dpy, cattr, cfgs, 64, &n);
        for (int i = 0; i < n; ++i) { getattr(dpy, cfgs[i], 0x302E, &vis); if ((uint32_t)vis == 0x34325258) { cfg = cfgs[i]; break; } }     /* GBM_FORMAT_XRGB8888 */
        void *(*gbm_surface_create)(void *, uint32_t, uint32_t, uint32_t, uint32_t) = dlsym(gbm, "gbm_surface_create");
        gbm_lock_front = dlsym(gbm, "gbm_surface_lock_front_buffer"); gbm_release = dlsym(gbm, "gbm_surface_release_buffer");
        union { void *p; uint32_t u32; } (*bo_handle)(void *) = dlsym(gbm, "gbm_bo_get_handle");
        gbm_bo_handle_u32 = (uint32_t (*)(void *))bo_handle;                /* (the union is returned in a register: the low 32 bits are the handle) */
        gbm_surf = cfg ? gbm_surface_create(dev, w, h, 0x34325258, 1 | 4) : NULL;
        void *(*createwin)(void *, void *, void *, const intptr_t *) = dlsym(egl, "eglCreatePlatformWindowSurface");
        wsurf = gbm_surf ? createwin(dpy, cfg, gbm_surf, NULL) : NULL;
        eglSwapBuffers_ = dlsym(egl, "eglSwapBuffers");
        drm_fd = fd; egl_dpy = dpy;
        if (!wsurf) { fprintf(stderr, "glshim: no GBM window surface (0x%x): reading the picture back instead\n", eglGetError_()); gpu_mode = 0; cfg = NULL; }
        else egl_win = wsurf;
    }
    void *ctx = eglCreateContext_(dpy, cfg, NULL, NULL);
    if (!ctx || !eglMakeCurrent_(dpy, wsurf, wsurf, ctx)) { fprintf(stderr, "glshim: no OpenGL context (0x%x)\n", eglGetError_()); return NULL; }
    shim_load_gl();
    void (*glGenFramebuffers)(int, unsigned *) = shim_getproc("glGenFramebuffers"), (*glBindFramebuffer)(unsigned, unsigned) = shim_getproc("glBindFramebuffer");
    void (*glGenRenderbuffers)(int, unsigned *) = shim_getproc("glGenRenderbuffers"), (*glBindRenderbuffer)(unsigned, unsigned) = shim_getproc("glBindRenderbuffer");
    void (*glRenderbufferStorage)(unsigned, unsigned, int, int) = shim_getproc("glRenderbufferStorage"), (*glFramebufferRenderbuffer)(unsigned, unsigned, unsigned, unsigned) = shim_getproc("glFramebufferRenderbuffer");
    const unsigned char *(*glGetString)(unsigned) = shim_getproc("glGetString");
    unsigned (*glCheckFramebufferStatus)(unsigned) = shim_getproc("glCheckFramebufferStatus");
    unsigned fb, cb, db;
    if (gpu_mode) goto framebuffer_done;
    glGenFramebuffers(1, &fb); glBindFramebuffer(0x8D40, fb);
    glGenRenderbuffers(1, &cb); glBindRenderbuffer(0x8D41, cb); glRenderbufferStorage(0x8D41, 0x8058, w, h); glFramebufferRenderbuffer(0x8D40, 0x8CE0, 0x8D41, cb);
    glGenRenderbuffers(1, &db); glBindRenderbuffer(0x8D41, db); glRenderbufferStorage(0x8D41, 0x81A6, w, h); glFramebufferRenderbuffer(0x8D40, 0x8D00, 0x8D41, db);
framebuffer_done:
    fprintf(stderr, "glshim: %s | %s | %s %dx%d\n", glGetString(0x1F01), glGetString(0x1F02), gpu_mode ? "GBM window surface (the GPU shows the buffer)" : "framebuffer", w, h);
    if (getenv("GLSHIM_WIN")) {
        const char *path = getenv("GLSHIM_WIN"); size_t size = PIX_OFF + (size_t)w * h * 4;
        mkdir("/dev", 0755); mkdir("/dev/shm", 0755);
        int sfd = open(path, O_RDWR | O_CREAT, 0666);
        if (sfd < 0) perror("glshim: open window file");
        if (sfd >= 0 && ftruncate(sfd, size) == 0) {
            void *m = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, sfd, 0);
            if (m != MAP_FAILED) { shared = m; shared[1] = w; shared[2] = h; shared[3] = 0; shared[4] = 0; shared[5] = 0; shared[6] = 0; shared[0] = 0x57474C53; }
        }
        fprintf(stderr, "glshim: window %s %s\n", path, shared ? "ok" : "FAILED");
    }
    win.w = w; win.h = h; win.px = malloc((size_t)w * h * 4); win.cx = w / 2.0; win.cy = h / 2.0; t0 = now();
    (void)title;
    return &win;
}
void glfwDestroyWindow(GLFWwindow *w) { (void)w; if (shared) shared[3] |= 2; }
void glfwMakeContextCurrent(GLFWwindow *w) { (void)w; }
void glfwSwapInterval(int i) { (void)i; }
static void write_ppm(GLFWwindow *w, const char *path) {
    FILE *f = fopen(path, "wb"); if (!f) { perror(path); return; }
    fprintf(f, "P6\n%d %d\n255\n", w->w, w->h);
    for (int y = w->h - 1; y >= 0; --y) for (int x = 0; x < w->w; ++x) fwrite(w->px + ((size_t)y * w->w + x) * 4, 1, 3, f);
    fclose(f);
}
static double t_fin, t_read, t_conv;
/* the picture is read back through two pixel buffer objects (the host works on the next picture while this program converts the previous one): the window shows the frame before the last one drawn */
static unsigned pbo[2]; static int pbo_i, pbo_ready;
static void (*glGenBuffers_)(int, unsigned *), (*glBindBuffer_)(unsigned, unsigned), (*glBufferData_)(unsigned, long, const void *, unsigned);
static void *(*glMapBuffer_)(unsigned, unsigned); static unsigned (*glUnmapBuffer_)(unsigned);
void glfwSwapBuffers(GLFWwindow *w) {
    if (gpu_mode) {
        eglSwapBuffers_(egl_dpy, egl_win);
        void *bo = gbm_lock_front(gbm_surf);
        if (bo) {
            uint32_t res = resource_of(gbm_bo_handle_u32(bo));
            ++w->frames;
            if (shared) { shared[7] = res; shared[4] = w->frames; }
            if (getenv("GLSHIM_DEBUG") && w->frames % 60 == 0) fprintf(stderr, "glshim: GPU buffer %u, %.1f fps overall\n", res, w->frames / (now() - t0));
            if (prev_bo) gbm_release(gbm_surf, prev_bo);
            prev_bo = bo;
        }
        return;
    }
    double a = now();
    int want = getenv("GLSHIM_FRAMES") ? atoi(getenv("GLSHIM_FRAMES")) : 0;
    if (!glGenBuffers_) {
        glGenBuffers_ = shim_getproc("glGenBuffers"); glBindBuffer_ = shim_getproc("glBindBuffer"); glBufferData_ = shim_getproc("glBufferData"); glMapBuffer_ = shim_getproc("glMapBuffer"); glUnmapBuffer_ = shim_getproc("glUnmapBuffer");
        glGenBuffers_(2, pbo);
        for (int i = 0; i < 2; ++i) { glBindBuffer_(0x88EB, pbo[i]); glBufferData_(0x88EB, (long)w->w * w->h * 4, NULL, 0x88E1); }
        glBindBuffer_(0x88EB, 0);
    }
    glBindBuffer_(0x88EB, pbo[pbo_i]);
    glReadPixels(0, 0, w->w, w->h, GL_RGBA, GL_UNSIGNED_BYTE, 0);               /* (into the buffer: does not wait) */
    double b = now();
    if (pbo_ready || want) {                                                      /* the buffer of the previous picture (or, for a test that wants this very frame, this one) */
        glBindBuffer_(0x88EB, pbo[want ? pbo_i : pbo_i ^ 1]);
        void *m = glMapBuffer_(0x88EB, 0x88B8);
        if (m) { memcpy(w->px, m, (size_t)w->w * w->h * 4); glUnmapBuffer_(0x88EB); }
    }
    glBindBuffer_(0x88EB, 0);
    pbo_i ^= 1; pbo_ready = 1;
    double c = now();
    ++w->frames;
    if (shared) {                                                      /* RGBA, bottom row first -> 0x00RRGGBB, top row first */
        uint32_t *dst = (uint32_t *)((char *)shared + PIX_OFF);
        for (int y = 0; y < w->h; ++y) {
            const unsigned char *src = w->px + (size_t)(w->h - 1 - y) * w->w * 4; uint32_t *d = dst + (size_t)y * w->w;
            for (int x = 0; x < w->w; ++x) d[x] = (uint32_t)src[x * 4] << 16 | (uint32_t)src[x * 4 + 1] << 8 | src[x * 4 + 2];
        }
        shared[4] = w->frames;
    }
    t_fin += b - a; t_read += c - b; t_conv += now() - c;
    if (getenv("GLSHIM_DEBUG") && w->frames % 60 == 0) { fprintf(stderr, "glshim: per frame: read request %.1f ms, wait for the previous picture %.1f ms, convert+share %.1f ms (%.1f fps overall)\n", t_fin * 1000 / 60, t_read * 1000 / 60, t_conv * 1000 / 60, w->frames / (now() - t0)); t_fin = t_read = t_conv = 0; }
    if (want && w->frames == want) {
        long sum = 0; for (size_t i = 0; i < (size_t)w->w * w->h; ++i) sum += w->px[i * 4] + w->px[i * 4 + 1] * 3 + w->px[i * 4 + 2] * 7;
        fprintf(stderr, "glshim: frame %d checksum %ld, %.1f fps\n", w->frames, sum, w->frames / (now() - t0));
        if (getenv("GLSHIM_OUT")) write_ppm(w, getenv("GLSHIM_OUT"));
        w->closing = 1;
    }
}
void glfwPollEvents(void) {
    if (!shared) return;
    if (shared[3] & 4) win.closing = 1;
    int64_t wr = shared[5];
    while (ring_read < wr) {
        volatile int64_t *e = shared + 8 + (ring_read & 255) * 4; int64_t t = e[0], a = e[1], b = e[2]; ++ring_read;
        if (getenv("GLSHIM_DEBUG")) fprintf(stderr, "glshim: event %d %d %d\n", (int)t, (int)a, (int)b);
        if (t == 1) {                                                  /* a key: scan code | extended << 8, b down */
            int k = scan_key((int)(a & 255), (int)(a >> 8));
            if (k > 0 && k < 512) { int was = win.keys[k]; win.keys[k] = (unsigned char)b; if (win.key) win.key(&win, k, (int)a, b ? (was ? GLFW_REPEAT : GLFW_PRESS) : GLFW_RELEASE, 0); }
        } else if (t == 2) { win.cx += (double)a; win.cy += (double)b; }
        else if (t == 3 && a >= 0 && a < 3) { win.btn[a] = (unsigned char)b; if (win.mouse) win.mouse(&win, (int)a, b ? GLFW_PRESS : GLFW_RELEASE, 0); }
        else if (t == 4) { if (win.scroll) win.scroll(&win, 0.0, (double)a); }
        else if (t == 5) { if (win.chr) win.chr(&win, (unsigned)a); }
        else if (t == 6 && win.cursor_mode != GLFW_CURSOR_DISABLED) { win.cx = (double)a; win.cy = (double)b; }
    }
    shared[6] = ring_read;
}
int glfwWindowShouldClose(GLFWwindow *w) { return w->closing; }
void glfwGetFramebufferSize(GLFWwindow *w, int *x, int *y) { *x = w->w; *y = w->h; }
void glfwGetWindowSize(GLFWwindow *w, int *x, int *y) { *x = w->w; *y = w->h; }
int glfwGetKey(GLFWwindow *w, int k) { return k > 0 && k < 512 ? w->keys[k] : 0; }
int glfwGetMouseButton(GLFWwindow *w, int b) { return b >= 0 && b < 3 ? w->btn[b] : 0; }
void glfwGetCursorPos(GLFWwindow *w, double *x, double *y) { *x = w->cx; *y = w->cy; }
void glfwSetCursorPos(GLFWwindow *w, double x, double y) { w->cx = x; w->cy = y; }
void glfwSetInputMode(GLFWwindow *w, int m, int v) { if (m == GLFW_CURSOR) { w->cursor_mode = v; if (shared) { if (v == GLFW_CURSOR_DISABLED) shared[3] |= 1; else shared[3] &= ~1; } } }
int glfwGetInputMode(GLFWwindow *w, int m) { return m == GLFW_CURSOR ? w->cursor_mode : 0; }
int glfwGetWindowAttrib(GLFWwindow *w, int a) { (void)w; return a == GLFW_FOCUSED; }
GLFWkeyfun glfwSetKeyCallback(GLFWwindow *w, GLFWkeyfun f) { GLFWkeyfun o = w->key; w->key = f; return o; }
GLFWscrollfun glfwSetScrollCallback(GLFWwindow *w, GLFWscrollfun f) { GLFWscrollfun o = w->scroll; w->scroll = f; return o; }
GLFWmousebuttonfun glfwSetMouseButtonCallback(GLFWwindow *w, GLFWmousebuttonfun f) { GLFWmousebuttonfun o = w->mouse; w->mouse = f; return o; }
GLFWcharfun glfwSetCharCallback(GLFWwindow *w, GLFWcharfun f) { GLFWcharfun o = w->chr; w->chr = f; return o; }
