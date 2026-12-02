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
#include "GLFW/glfw3.h"
void *(*shim_getproc)(const char *);
void shim_load_gl(void);
struct GLFWwindow { int w, h, closing, frames; int cursor_mode; double cx, cy; GLFWkeyfun key; GLFWscrollfun scroll; GLFWmousebuttonfun mouse; GLFWcharfun chr; unsigned char *px; };
static struct GLFWwindow win;
static int (*eglInitialize_)(void *, int *, int *), (*eglBindAPI_)(unsigned), (*eglMakeCurrent_)(void *, void *, void *, void *), (*eglGetError_)(void);
static void *(*eglGetPlatformDisplay_)(unsigned, void *, const intptr_t *), *(*eglCreateContext_)(void *, void *, void *, const int *);
static double t0;
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
int glfwInit(void) { return 1; }
void glfwTerminate(void) {}
void glfwWindowHint(int h, int v) { (void)h; (void)v; }
GLFWmonitor *glfwGetPrimaryMonitor(void) { return (GLFWmonitor *)1; }
const GLFWvidmode *glfwGetVideoMode(GLFWmonitor *m) { static GLFWvidmode vm = { 854, 480, 8, 8, 8, 60 }; (void)m; return &vm; }
GLFWwindow *glfwCreateWindow(int w, int h, const char *title, GLFWmonitor *m, GLFWwindow *share) {
    (void)m; (void)share;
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
    void *ctx = eglCreateContext_(dpy, NULL, NULL, NULL);
    if (!ctx || !eglMakeCurrent_(dpy, NULL, NULL, ctx)) { fprintf(stderr, "glshim: no OpenGL context (0x%x)\n", eglGetError_()); return NULL; }
    shim_load_gl();
    void (*glGenFramebuffers)(int, unsigned *) = shim_getproc("glGenFramebuffers"), (*glBindFramebuffer)(unsigned, unsigned) = shim_getproc("glBindFramebuffer");
    void (*glGenRenderbuffers)(int, unsigned *) = shim_getproc("glGenRenderbuffers"), (*glBindRenderbuffer)(unsigned, unsigned) = shim_getproc("glBindRenderbuffer");
    void (*glRenderbufferStorage)(unsigned, unsigned, int, int) = shim_getproc("glRenderbufferStorage"), (*glFramebufferRenderbuffer)(unsigned, unsigned, unsigned, unsigned) = shim_getproc("glFramebufferRenderbuffer");
    const unsigned char *(*glGetString)(unsigned) = shim_getproc("glGetString");
    unsigned (*glCheckFramebufferStatus)(unsigned) = shim_getproc("glCheckFramebufferStatus");
    unsigned fb, cb, db;
    glGenFramebuffers(1, &fb); glBindFramebuffer(0x8D40, fb);
    glGenRenderbuffers(1, &cb); glBindRenderbuffer(0x8D41, cb); glRenderbufferStorage(0x8D41, 0x8058, w, h); glFramebufferRenderbuffer(0x8D40, 0x8CE0, 0x8D41, cb);
    glGenRenderbuffers(1, &db); glBindRenderbuffer(0x8D41, db); glRenderbufferStorage(0x8D41, 0x81A6, w, h); glFramebufferRenderbuffer(0x8D40, 0x8D00, 0x8D41, db);
    fprintf(stderr, "glshim: %s | %s | framebuffer %dx%d status 0x%x\n", glGetString(0x1F01), glGetString(0x1F02), w, h, glCheckFramebufferStatus(0x8D40));
    win.w = w; win.h = h; win.px = malloc((size_t)w * h * 4); win.cx = w / 2.0; win.cy = h / 2.0; t0 = now();
    (void)title;
    return &win;
}
void glfwDestroyWindow(GLFWwindow *w) { (void)w; }
void glfwMakeContextCurrent(GLFWwindow *w) { (void)w; }
void glfwSwapInterval(int i) { (void)i; }
static void write_ppm(GLFWwindow *w, const char *path) {
    FILE *f = fopen(path, "wb"); if (!f) { perror(path); return; }
    fprintf(f, "P6\n%d %d\n255\n", w->w, w->h);
    for (int y = w->h - 1; y >= 0; --y) for (int x = 0; x < w->w; ++x) fwrite(w->px + ((size_t)y * w->w + x) * 4, 1, 3, f);
    fclose(f);
}
void glfwSwapBuffers(GLFWwindow *w) {
    glFinish();
    glReadPixels(0, 0, w->w, w->h, GL_RGBA, GL_UNSIGNED_BYTE, w->px);
    ++w->frames;
    int want = getenv("GLSHIM_FRAMES") ? atoi(getenv("GLSHIM_FRAMES")) : 0;
    if (want && w->frames == want) {
        long sum = 0; for (size_t i = 0; i < (size_t)w->w * w->h; ++i) sum += w->px[i * 4] + w->px[i * 4 + 1] * 3 + w->px[i * 4 + 2] * 7;
        fprintf(stderr, "glshim: frame %d checksum %ld, %.1f fps\n", w->frames, sum, w->frames / (now() - t0));
        if (getenv("GLSHIM_OUT")) write_ppm(w, getenv("GLSHIM_OUT"));
        w->closing = 1;
    }
}
void glfwPollEvents(void) {}
int glfwWindowShouldClose(GLFWwindow *w) { return w->closing; }
void glfwGetFramebufferSize(GLFWwindow *w, int *x, int *y) { *x = w->w; *y = w->h; }
void glfwGetWindowSize(GLFWwindow *w, int *x, int *y) { *x = w->w; *y = w->h; }
int glfwGetKey(GLFWwindow *w, int k) { (void)w; (void)k; return 0; }
int glfwGetMouseButton(GLFWwindow *w, int b) { (void)w; (void)b; return 0; }
void glfwGetCursorPos(GLFWwindow *w, double *x, double *y) { *x = w->cx; *y = w->cy; }
void glfwSetCursorPos(GLFWwindow *w, double x, double y) { w->cx = x; w->cy = y; }
void glfwSetInputMode(GLFWwindow *w, int m, int v) { if (m == GLFW_CURSOR) w->cursor_mode = v; }
int glfwGetInputMode(GLFWwindow *w, int m) { return m == GLFW_CURSOR ? w->cursor_mode : 0; }
int glfwGetWindowAttrib(GLFWwindow *w, int a) { (void)w; return a == GLFW_FOCUSED; }
GLFWkeyfun glfwSetKeyCallback(GLFWwindow *w, GLFWkeyfun f) { GLFWkeyfun o = w->key; w->key = f; return o; }
GLFWscrollfun glfwSetScrollCallback(GLFWwindow *w, GLFWscrollfun f) { GLFWscrollfun o = w->scroll; w->scroll = f; return o; }
GLFWmousebuttonfun glfwSetMouseButtonCallback(GLFWwindow *w, GLFWmousebuttonfun f) { GLFWmousebuttonfun o = w->mouse; w->mouse = f; return o; }
GLFWcharfun glfwSetCharCallback(GLFWwindow *w, GLFWcharfun f) { GLFWcharfun o = w->chr; w->chr = f; return o; }
