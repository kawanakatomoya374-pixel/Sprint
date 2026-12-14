/* sp-wlclient: a test client for sp-wlcomp (wl_shm + xdg_toplevel). Opens a W x H window (default 200x120), fills it with a known pattern
   (left half red 0xff0000, right half green 0x00ff00, a blue 20x20 square at the top left), waits for the frame callback, prints WLCLIENT PASS. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"

static struct wl_compositor *comp; static struct wl_shm *shm; static struct xdg_wm_base *wm;
static int configured, done_frame;
static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t v) {
    if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
    else if (!strcmp(iface, "wl_shm")) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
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
static void frame_done(void *d, struct wl_callback *cb, uint32_t t) { done_frame = 1; wl_callback_destroy(cb); }
static const struct wl_callback_listener frame_l = { frame_done };

int main(int argc, char **argv) {
    int w = argc > 1 ? atoi(argv[1]) : 200, h = argc > 2 ? atoi(argv[2]) : 120;
    struct wl_display *dpy = wl_display_connect(NULL);
    if (!dpy) { printf("WLCLIENT connect failed\n"); return 1; }
    struct wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &reg_l, NULL);
    wl_display_roundtrip(dpy);
    if (!comp || !shm || !wm) { printf("WLCLIENT missing globals comp=%p shm=%p wm=%p\n", (void *)comp, (void *)shm, (void *)wm); return 1; }
    xdg_wm_base_add_listener(wm, &wm_l, NULL);
    struct wl_surface *surf = wl_compositor_create_surface(comp);
    struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf);
    xdg_surface_add_listener(xs, &xs_l, NULL);
    struct xdg_toplevel *top = xdg_surface_get_toplevel(xs);
    xdg_toplevel_add_listener(top, &top_l, NULL);
    xdg_toplevel_set_title(top, "sp-wlclient");
    wl_surface_commit(surf);
    while (!configured) if (wl_display_dispatch(dpy) < 0) { printf("WLCLIENT dispatch failed\n"); return 1; }
    int stride = w * 4, size = stride * h;
    int fd = memfd_create("wlbuf", 0);
    if (fd < 0 || ftruncate(fd, size)) { printf("WLCLIENT memfd failed\n"); return 1; }
    uint32_t *px = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) px[y * w + x] = x < w / 2 ? 0xffff0000 : 0xff00ff00;
    for (int y = 0; y < 20; y++) for (int x = 0; x < 20; x++) px[y * w + x] = 0xff0000ff;
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
    struct wl_buffer *buf = wl_shm_pool_create_buffer(pool, 0, w, h, stride, WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool); close(fd);
    wl_surface_attach(surf, buf, 0, 0);
    wl_surface_damage(surf, 0, 0, w, h);
    struct wl_callback *cb = wl_surface_frame(surf);
    wl_callback_add_listener(cb, &frame_l, NULL);
    wl_surface_commit(surf);
    while (!done_frame) if (wl_display_dispatch(dpy) < 0) { printf("WLCLIENT dispatch failed\n"); return 1; }
    printf("WLCLIENT PASS %dx%d\n", w, h); fflush(stdout);
    if (getenv("WLCLIENT_HOLD")) sleep(atoi(getenv("WLCLIENT_HOLD")));
    return 0;
}
