/* sp-wldmabuf: a zwp_linux_dmabuf_v1 test client for sp-wlcomp. The buffer is a GBM buffer object (WLDMA_SRC=gbm, the render node) or a memfd (the default, for a host without
   a render node); its descriptor goes to the compositor as a dmabuf. The pattern is the same as sp-wlclient: left half red, right half green, blue 20x20 square top left. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <wayland-client.h>
#include <gbm.h>
#include "xdg-shell-client-protocol.h"
#include "linux-dmabuf-unstable-v1-client-protocol.h"
#define FOURCC_XRGB8888 0x34325258

static struct wl_compositor *comp; static struct xdg_wm_base *wm; static struct zwp_linux_dmabuf_v1 *dma;
static int configured, done_frame, got_fmt, got_linear;
static void dm_format(void *d, struct zwp_linux_dmabuf_v1 *z, uint32_t f) { if (f == FOURCC_XRGB8888) got_fmt = 1; }
static void dm_mod(void *d, struct zwp_linux_dmabuf_v1 *z, uint32_t f, uint32_t hi, uint32_t lo) { if (f == FOURCC_XRGB8888) { got_fmt = 1; if (!hi && !lo) got_linear = 1; } }
static const struct zwp_linux_dmabuf_v1_listener dm_l = { dm_format, dm_mod };
static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t v) {
    if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
    else if (!strcmp(iface, "xdg_wm_base")) wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
    else if (!strcmp(iface, "zwp_linux_dmabuf_v1")) { dma = wl_registry_bind(r, name, &zwp_linux_dmabuf_v1_interface, v > 3 ? 3 : v); zwp_linux_dmabuf_v1_add_listener(dma, &dm_l, NULL); }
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
static void frame_done(void *d, struct wl_callback *cb, uint32_t t) { done_frame = 1; wl_callback_destroy(cb); }
static const struct wl_callback_listener frame_l = { frame_done };

int main(int argc, char **argv) {
    int w = argc > 1 ? atoi(argv[1]) : 200, h = argc > 2 ? atoi(argv[2]) : 120;
    struct wl_display *dpy = wl_display_connect(NULL);
    if (!dpy) { printf("WLDMA connect failed\n"); return 1; }
    struct wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &reg_l, NULL);
    wl_display_roundtrip(dpy); wl_display_roundtrip(dpy);
    if (!comp || !wm || !dma) { printf("WLDMA missing globals comp=%p wm=%p dmabuf=%p\n", (void *)comp, (void *)wm, (void *)dma); return 1; }
    printf("WLDMA dmabuf global: XRGB8888 %s, linear %s\n", got_fmt ? "yes" : "no", got_linear ? "yes" : "no"); fflush(stdout);
    xdg_wm_base_add_listener(wm, &wm_l, NULL);
    struct wl_surface *surf = wl_compositor_create_surface(comp);
    struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf);
    xdg_surface_add_listener(xs, &xs_l, NULL);
    struct xdg_toplevel *top = xdg_surface_get_toplevel(xs);
    xdg_toplevel_add_listener(top, &top_l, NULL);
    xdg_toplevel_set_title(top, "sp-wldmabuf");
    wl_surface_commit(surf);
    while (!configured) if (wl_display_dispatch(dpy) < 0) { printf("WLDMA dispatch failed\n"); return 1; }

    int fd, stride; size_t size;
    const char *src = getenv("WLDMA_SRC");
    if (src && !strcmp(src, "gbm")) {
        int drm = open("/dev/dri/renderD128", O_RDWR | O_CLOEXEC);
        if (drm < 0) { perror("WLDMA open render node"); return 1; }
        struct gbm_device *gd = gbm_create_device(drm);
        struct gbm_bo *bo = NULL;
        uint32_t tries[] = { GBM_BO_USE_LINEAR | GBM_BO_USE_RENDERING, GBM_BO_USE_RENDERING, GBM_BO_USE_LINEAR, 0 };
        for (int i = 0; gd && !bo && i < 4; i++) { bo = gbm_bo_create(gd, w, h, GBM_FORMAT_XRGB8888, tries[i]); printf("WLDMA gbm_bo_create flags 0x%x: %s\n", tries[i], bo ? "ok" : "failed"); fflush(stdout); }
        if (gd) printf("WLDMA gbm backend %s\n", gbm_device_get_backend_name(gd));
        if (!bo) { printf("WLDMA gbm_bo_create failed\n"); return 1; }
        stride = gbm_bo_get_stride(bo); fd = gbm_bo_get_fd(bo); size = (size_t)stride * h;
        printf("WLDMA gbm bo %dx%d stride %d fd %d\n", w, h, stride, fd); fflush(stdout);
        if (fd < 0) { printf("WLDMA gbm_bo_get_fd failed\n"); return 1; }
    } else {
        stride = w * 4; size = (size_t)stride * h;
        fd = memfd_create("wldma", 0);
        if (fd < 0 || ftruncate(fd, size)) { printf("WLDMA memfd failed\n"); return 1; }
    }
    uint32_t *px = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (px == MAP_FAILED) { perror("WLDMA mmap"); return 1; }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) px[y * (stride / 4) + x] = x < w / 2 ? 0x00ff0000 : 0x0000ff00;
    for (int y = 0; y < 20; y++) for (int x = 0; x < 20; x++) px[y * (stride / 4) + x] = 0x000000ff;
    struct zwp_linux_buffer_params_v1 *p = zwp_linux_dmabuf_v1_create_params(dma);
    zwp_linux_buffer_params_v1_add(p, fd, 0, 0, stride, 0, 0);
    struct wl_buffer *buf = zwp_linux_buffer_params_v1_create_immed(p, w, h, FOURCC_XRGB8888, 0);
    zwp_linux_buffer_params_v1_destroy(p);
    wl_surface_attach(surf, buf, 0, 0);
    wl_surface_damage(surf, 0, 0, w, h);
    struct wl_callback *cb = wl_surface_frame(surf);
    wl_callback_add_listener(cb, &frame_l, NULL);
    wl_surface_commit(surf);
    while (!done_frame) if (wl_display_dispatch(dpy) < 0) { printf("WLDMA dispatch failed\n"); return 1; }
    printf("WLDMA PASS %dx%d\n", w, h); fflush(stdout);
    if (getenv("WLDMA_HOLD")) sleep(atoi(getenv("WLDMA_HOLD")));
    return 0;
}
