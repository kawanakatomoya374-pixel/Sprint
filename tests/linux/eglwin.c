/* Mesa's EGL on a GBM *window* surface of the DRM render node: the picture of a GL program lands in a buffer object (a virtio-gpu resource) that the desktop compositor can sample directly.
 * Clears the surface, swaps, takes the front buffer and prints its GEM handle and the resource number of the host (RESOURCE_INFO). No EGL/GBM headers: dlopen. Build: gcc -O2 -o eglwin eglwin.c -ldl */
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <string.h>
#include <dlfcn.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <drm/virtgpu_drm.h>
typedef union { void *ptr; uint32_t u32; uint64_t u64; } gbm_handle;
int main(void) {
    int fd = open("/dev/dri/renderD128", O_RDWR);
    if (fd < 0) { perror("open"); return 1; }
    void *gbm = dlopen("libgbm.so.1", RTLD_NOW), *egl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_GLOBAL);
    void *(*gbm_create_device)(int) = dlsym(gbm, "gbm_create_device");
    void *(*gbm_surface_create)(void *, uint32_t, uint32_t, uint32_t, uint32_t) = dlsym(gbm, "gbm_surface_create");
    void *(*lock_front)(void *) = dlsym(gbm, "gbm_surface_lock_front_buffer");
    void (*release)(void *, void *) = dlsym(gbm, "gbm_surface_release_buffer");
    gbm_handle (*bo_handle)(void *) = dlsym(gbm, "gbm_bo_get_handle");
    uint32_t (*bo_width)(void *) = dlsym(gbm, "gbm_bo_get_width"), (*bo_stride)(void *) = dlsym(gbm, "gbm_bo_get_stride");
    void *(*eglGetProcAddress)(const char *) = dlsym(egl, "eglGetProcAddress");
    void *dev = gbm_create_device(fd);
    void *(*getdpy)(unsigned, void *, const intptr_t *) = dlsym(egl, "eglGetPlatformDisplay");
    int (*init)(void *, int *, int *) = dlsym(egl, "eglInitialize"), (*chooseconfig)(void *, const int *, void **, int, int *) = dlsym(egl, "eglChooseConfig");
    int (*getattr)(void *, void *, int, int *) = dlsym(egl, "eglGetConfigAttrib"), (*bindapi)(unsigned) = dlsym(egl, "eglBindAPI");
    int (*makecur)(void *, void *, void *, void *) = dlsym(egl, "eglMakeCurrent"), (*swap)(void *, void *) = dlsym(egl, "eglSwapBuffers"), (*geterr)(void) = dlsym(egl, "eglGetError");
    void *(*createctx)(void *, void *, void *, const int *) = dlsym(egl, "eglCreateContext");
    void *(*createwin)(void *, void *, void *, const intptr_t *) = dlsym(egl, "eglCreatePlatformWindowSurface");
    void *dpy = getdpy(0x31D7, dev, NULL); int maj, min;
    printf("WIN display init %d\n", init(dpy, &maj, &min));
    int cattr[] = { 0x3033, 4, 0x3040, 8, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3025, 24, 0x3038 };
    void *cfgs[64]; int n = 0;
    chooseconfig(dpy, cattr, cfgs, 64, &n);
    void *cfg = NULL; int vis = 0;
    for (int i = 0; i < n; ++i) { getattr(dpy, cfgs[i], 0x302E, &vis); if ((uint32_t)vis == 0x34325258) { cfg = cfgs[i]; break; } }     /* GBM_FORMAT_XRGB8888 */
    printf("WIN configs %d, XRGB8888 config %s\n", n, cfg ? "found" : "MISSING");
    if (!cfg) return 1;
    void *surf = gbm_surface_create(dev, 320, 200, 0x34325258, 1 | 4);                   /* GBM_BO_USE_SCANOUT | RENDERING */
    printf("WIN gbm surface %s\n", surf ? "ok" : "FAILED");
    bindapi(0x30A2);
    void *ctx = createctx(dpy, cfg, NULL, NULL);
    void *win = createwin(dpy, cfg, surf, NULL);
    printf("WIN context %s, window surface %s (error 0x%x)\n", ctx ? "ok" : "FAILED", win ? "ok" : "FAILED", geterr());
    if (!ctx || !win) return 1;
    printf("WIN make current %d\n", makecur(dpy, win, win, ctx));
    void (*glClearColor)(float, float, float, float) = eglGetProcAddress("glClearColor"), (*glClear)(unsigned) = eglGetProcAddress("glClear"), (*glFinish)(void) = eglGetProcAddress("glFinish");
    for (int frame = 0; frame < 4; ++frame) {
        glClearColor(frame == 0 ? 1.f : 0.f, frame == 1 ? 1.f : 0.f, frame >= 2 ? 1.f : 0.f, 1.f); glClear(0x4000); glFinish();
        printf("WIN swap %d\n", swap(dpy, win));
        void *bo = lock_front(surf);
        if (!bo) { printf("WIN no front buffer\n"); return 1; }
        uint32_t h = bo_handle(bo).u32;
        struct drm_virtgpu_resource_info ri; memset(&ri, 0, sizeof ri); ri.bo_handle = h;
        int r = ioctl(fd, DRM_IOCTL_VIRTGPU_RESOURCE_INFO, &ri);
        printf("WIN frame %d: bo %ux? stride %u handle %u -> resource %u size %u (ioctl %d)\n", frame, bo_width(bo), bo_stride(bo), h, ri.res_handle, ri.size, r);
        release(surf, bo);
    }
    printf("WIN done\n");
    return 0;
}
