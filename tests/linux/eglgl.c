/* Mesa's EGL on the DRM render node: GBM device on /dev/dri/renderD128, a GLES2 context without a surface, a framebuffer object cleared to green and read back.
 * No EGL/GLES headers needed: the libraries are opened with dlopen and the few entry points declared here. Build: gcc -O2 -o eglgl eglgl.c -ldl */
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <dlfcn.h>
#include <stdint.h>
typedef void *(*gbm_create_t)(int);
typedef void *(*eglGetPlatformDisplay_t)(unsigned, void *, const intptr_t *);
typedef unsigned (*eglInitialize_t)(void *, int *, int *);
typedef unsigned (*eglBindAPI_t)(unsigned);
typedef void *(*eglCreateContext_t)(void *, void *, void *, const int *);
typedef unsigned (*eglMakeCurrent_t)(void *, void *, void *, void *);
typedef void *(*eglGetProcAddress_t)(const char *);
typedef int (*eglGetError_t)(void);
typedef const char *(*eglQueryString_t)(void *, int);
int main(void) {
    int fd = open("/dev/dri/renderD128", O_RDWR);
    if (fd < 0) { perror("open"); return 1; }
    void *gbm = dlopen("libgbm.so.1", RTLD_NOW), *egl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_GLOBAL);
    if (!gbm || !egl) { printf("EGL dlopen failed: %s\n", dlerror()); return 1; }
    void *dev = ((gbm_create_t)dlsym(gbm, "gbm_create_device"))(fd);
    printf("EGL gbm device %s\n", dev ? "ok" : "FAILED");
    if (!dev) return 1;
    eglGetProcAddress_t gpa = dlsym(egl, "eglGetProcAddress");
    eglGetError_t err = dlsym(egl, "eglGetError");
    void *dpy = ((eglGetPlatformDisplay_t)dlsym(egl, "eglGetPlatformDisplay"))(0x31D7, dev, NULL);
    int maj = 0, min = 0;
    unsigned ok = dpy ? ((eglInitialize_t)dlsym(egl, "eglInitialize"))(dpy, &maj, &min) : 0;
    printf("EGL display %p initialize %u version %d.%d error 0x%x\n", dpy, ok, maj, min, err());
    if (!ok) return 1;
    printf("EGL vendor: %s\n", ((eglQueryString_t)dlsym(egl, "eglQueryString"))(dpy, 0x3053));
    ((eglBindAPI_t)dlsym(egl, "eglBindAPI"))(0x30A0);                       /* EGL_OPENGL_ES_API */
    int cattr[] = { 0x3098, 2, 0x3038 };                                    /* CONTEXT_CLIENT_VERSION 2 */
    void *ctx = ((eglCreateContext_t)dlsym(egl, "eglCreateContext"))(dpy, NULL, NULL, cattr);
    printf("EGL context %s (error 0x%x)\n", ctx ? "ok" : "FAILED", err());
    if (!ctx) return 1;
    unsigned cur = ((eglMakeCurrent_t)dlsym(egl, "eglMakeCurrent"))(dpy, NULL, NULL, ctx);
    printf("EGL make current (surfaceless) %u error 0x%x\n", cur, err());
    if (!cur) return 1;
    void (*glGenFramebuffers)(int, unsigned *) = gpa("glGenFramebuffers"), (*glBindFramebuffer)(unsigned, unsigned) = gpa("glBindFramebuffer");
    void (*glGenRenderbuffers)(int, unsigned *) = gpa("glGenRenderbuffers"), (*glBindRenderbuffer)(unsigned, unsigned) = gpa("glBindRenderbuffer");
    void (*glRenderbufferStorage)(unsigned, unsigned, int, int) = gpa("glRenderbufferStorage"), (*glFramebufferRenderbuffer)(unsigned, unsigned, unsigned, unsigned) = gpa("glFramebufferRenderbuffer");
    void (*glClearColor)(float, float, float, float) = gpa("glClearColor"), (*glClear)(unsigned) = gpa("glClear"), (*glFinish)(void) = gpa("glFinish");
    void (*glReadPixels)(int, int, int, int, unsigned, unsigned, void *) = gpa("glReadPixels");
    const unsigned char *(*glGetString)(unsigned) = gpa("glGetString");
    unsigned (*glCheckFramebufferStatus)(unsigned) = gpa("glCheckFramebufferStatus");
    printf("GL renderer: %s\nGL version: %s\n", glGetString(0x1F01), glGetString(0x1F02));
    unsigned fb, rb;
    glGenFramebuffers(1, &fb); glBindFramebuffer(0x8D40, fb);
    glGenRenderbuffers(1, &rb); glBindRenderbuffer(0x8D41, rb);
    glRenderbufferStorage(0x8D41, 0x8058, 64, 64);                           /* RGBA8 */
    glFramebufferRenderbuffer(0x8D40, 0x8CE0, 0x8D41, rb);
    printf("GL framebuffer status 0x%x\n", glCheckFramebufferStatus(0x8D40));
    glClearColor(0.f, 1.f, 0.f, 1.f); glClear(0x4000); glFinish();
    static unsigned char px[64 * 64 * 4];
    glReadPixels(0, 0, 64, 64, 0x1908, 0x1401, px);
    int green = 0; for (int i = 0; i < 64 * 64; ++i) green += px[i * 4] == 0 && px[i * 4 + 1] == 255 && px[i * 4 + 2] == 0 && px[i * 4 + 3] == 255;
    printf("EGL gl clear: %d of 4096 pixels are green\n", green);
    printf("EGL done\n");
    return 0;
}
