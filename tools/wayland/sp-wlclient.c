/* sp-wlclient: a test client for sp-wlcomp (wl_shm + xdg_toplevel). Opens a W x H window (default 200x120), fills it with a known pattern
   (left half red 0xff0000, right half green 0x00ff00, a blue 20x20 square at the top left), waits for the frame callback, prints WLCLIENT PASS. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <poll.h>
#include <time.h>
#include <wayland-client.h>
#include "xdg-shell-client-protocol.h"

static struct wl_compositor *comp; static struct wl_shm *shm; static struct xdg_wm_base *wm;
static int configured, done_frame;
static struct wl_seat *seat;
static void p_enter(void *d, struct wl_pointer *p, uint32_t s, struct wl_surface *sf, wl_fixed_t x, wl_fixed_t y) { printf("WLCLIENT enter %d %d\n", wl_fixed_to_int(x), wl_fixed_to_int(y)); fflush(stdout); }
static void p_leave(void *d, struct wl_pointer *p, uint32_t s, struct wl_surface *sf) { printf("WLCLIENT leave\n"); fflush(stdout); }
static void p_motion(void *d, struct wl_pointer *p, uint32_t t, wl_fixed_t x, wl_fixed_t y) { printf("WLCLIENT motion %d %d\n", wl_fixed_to_int(x), wl_fixed_to_int(y)); fflush(stdout); }
static void p_button(void *d, struct wl_pointer *p, uint32_t s, uint32_t t, uint32_t b, uint32_t st) { printf("WLCLIENT button %u %u\n", b, st); fflush(stdout); }
static void p_axis(void *d, struct wl_pointer *p, uint32_t t, uint32_t a, wl_fixed_t v) { printf("WLCLIENT axis %d\n", wl_fixed_to_int(v)); fflush(stdout); }
static void p_frame(void *d, struct wl_pointer *p) {}
static void p_src(void *d, struct wl_pointer *p, uint32_t s) {}
static void p_stop(void *d, struct wl_pointer *p, uint32_t t, uint32_t a) {}
static void p_disc(void *d, struct wl_pointer *p, uint32_t a, int32_t v) {}
static const struct wl_pointer_listener ptr_l = { p_enter, p_leave, p_motion, p_button, p_axis, p_frame, p_src, p_stop, p_disc };
static void k_keymap(void *d, struct wl_keyboard *k, uint32_t f, int fd, uint32_t sz) { printf("WLCLIENT keymap %u bytes\n", sz); fflush(stdout); close(fd); }
static void k_enter(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *sf, struct wl_array *keys) { printf("WLCLIENT kbenter\n"); fflush(stdout); }
static void k_leave(void *d, struct wl_keyboard *k, uint32_t s, struct wl_surface *sf) { printf("WLCLIENT kbleave\n"); fflush(stdout); }
static void k_key(void *d, struct wl_keyboard *k, uint32_t s, uint32_t t, uint32_t key, uint32_t st) { printf("WLCLIENT key %u %u\n", key, st); fflush(stdout); }
static void k_mods(void *d, struct wl_keyboard *k, uint32_t s, uint32_t a, uint32_t b, uint32_t c, uint32_t g) { if (a) { printf("WLCLIENT mods %u\n", a); fflush(stdout); } }
static void k_rep(void *d, struct wl_keyboard *k, int32_t r, int32_t dl) {}
static const struct wl_keyboard_listener kb_l = { k_keymap, k_enter, k_leave, k_key, k_mods, k_rep };
static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t v) {
    if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
    else if (!strcmp(iface, "wl_shm")) shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
    else if (!strcmp(iface, "wl_seat")) seat = wl_registry_bind(r, name, &wl_seat_interface, 5);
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
    if (getenv("WLCLIENT_WRAP")) {      /* what Mesa does for a window surface: a proxy wrapper of the display and an event queue */
        void *wr = wl_proxy_create_wrapper(dpy); printf("WLCLIENT wrapper %p\n", wr); fflush(stdout);
        struct wl_event_queue *q = wl_display_create_queue(dpy); wl_proxy_set_queue(wr, q); printf("WLCLIENT queue %p\n", (void *)q); fflush(stdout);
        wl_proxy_wrapper_destroy(wr); wl_event_queue_destroy(q); printf("WLCLIENT wrapper ok\n"); fflush(stdout);
    }
    struct wl_registry *reg = wl_display_get_registry(dpy);
    wl_registry_add_listener(reg, &reg_l, NULL);
    wl_display_roundtrip(dpy);
    if (!comp || !shm || !wm) { printf("WLCLIENT missing globals comp=%p shm=%p wm=%p\n", (void *)comp, (void *)shm, (void *)wm); return 1; }
    xdg_wm_base_add_listener(wm, &wm_l, NULL);
    if (getenv("WLCLIENT_INPUT") && seat) {
        wl_pointer_add_listener(wl_seat_get_pointer(seat), &ptr_l, NULL);
        wl_keyboard_add_listener(wl_seat_get_keyboard(seat), &kb_l, NULL);
    }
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
    if (getenv("WLCLIENT_HOLD")) {
        time_t end = time(NULL) + atoi(getenv("WLCLIENT_HOLD"));
        while (time(NULL) < end) {
            while (wl_display_prepare_read(dpy) != 0) wl_display_dispatch_pending(dpy);
            wl_display_flush(dpy);
            struct pollfd pf = { wl_display_get_fd(dpy), POLLIN, 0 };
            if (poll(&pf, 1, 200) > 0) wl_display_read_events(dpy); else wl_display_cancel_read(dpy);
            wl_display_dispatch_pending(dpy);
        }
    }
    return 0;
}
