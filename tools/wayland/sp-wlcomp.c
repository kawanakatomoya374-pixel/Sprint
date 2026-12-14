/* sp-wlcomp: a minimal Wayland compositor for the SprintOS Linux display (software, wl_shm only). It serves wl_compositor, wl_shm, wl_output, wl_seat
   (no devices yet) and xdg_wm_base, keeps the toplevel windows of its clients, and draws them into a shared 32-bit XRGB framebuffer file
   (WL_SCREEN, default /dev/shm/Wayland_screen0, WL_W x WL_H, default 1024x600) that the desktop shows like the X screen of Xvfb.
   Test aid: WL_DUMP=path writes the framebuffer as a binary PPM after every commit.
   build: see tools/wayland/build.sh */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <wayland-server.h>
#include "xdg-shell-server-protocol.h"

static int W = 1024, H = 600;
static uint32_t *fb;
static uint64_t *glhdr;                   /* WL_GLWIN: the desktop's game-window header (see guid.sp, GLView) */
static struct wl_display *dpy;
static struct wl_list surfaces;           /* struct surf, bottom to top */
static int next_x = 40, next_y = 40;

struct surf {
    struct wl_resource *res;
    struct wl_resource *buf, *pending_buf;
    int has_pending;
    struct wl_list link;
    int x, y, w, h;
    int mapped;
    struct wl_resource *xdg;              /* xdg_surface */
    struct wl_resource *top;              /* xdg_toplevel */
    uint32_t serial;
    struct wl_list frames;                /* wl_callback resources */
};
static void redraw(void) {
    for (int i = 0; i < W * H; i++) fb[i] = 0xff203a5c;      /* desktop colour */
    struct surf *s;
    wl_list_for_each(s, &surfaces, link) {
        if (!s->mapped || !s->buf) continue;
        struct wl_shm_buffer *sb = wl_shm_buffer_get(s->buf);
        if (!sb) continue;
        int bw = wl_shm_buffer_get_width(sb), bh = wl_shm_buffer_get_height(sb), st = wl_shm_buffer_get_stride(sb);
        uint32_t fmt = wl_shm_buffer_get_format(sb);
        wl_shm_buffer_begin_access(sb);
        uint8_t *src = wl_shm_buffer_get_data(sb);
        for (int y = 0; y < bh; y++) {
            int dy = s->y + y; if (dy < 0 || dy >= H) continue;
            uint32_t *row = (uint32_t *)(src + (size_t)y * st);
            for (int x = 0; x < bw; x++) {
                int dx = s->x + x; if (dx < 0 || dx >= W) continue;
                uint32_t p = row[x];
                if (fmt == WL_SHM_FORMAT_ARGB8888) {
                    uint32_t a = p >> 24, d = fb[dy * W + dx];
                    uint32_t r = (((p >> 16) & 255) * a + ((d >> 16) & 255) * (255 - a)) / 255, g = (((p >> 8) & 255) * a + ((d >> 8) & 255) * (255 - a)) / 255, bl = ((p & 255) * a + (d & 255) * (255 - a)) / 255;
                    fb[dy * W + dx] = 0xff000000 | r << 16 | g << 8 | bl;
                } else fb[dy * W + dx] = 0xff000000 | (p & 0xffffff);
            }
        }
        wl_shm_buffer_end_access(sb);
    }
    if (glhdr) { __sync_synchronize(); glhdr[4]++; }          /* frame counter: the desktop copies the picture when it changes */
    const char *dump = getenv("WL_DUMP");
    if (dump) {
        FILE *f = fopen(dump, "wb");
        if (f) { fprintf(f, "P6\n%d %d\n255\n", W, H); for (int i = 0; i < W * H; i++) { uint8_t c[3] = {fb[i] >> 16, fb[i] >> 8, fb[i]}; fwrite(c, 1, 3, f); } fclose(f); }
    }
}

/* ---- wl_compositor / wl_surface ---- */
static void surf_destroy_res(struct wl_resource *r) {
    struct surf *s = wl_resource_get_user_data(r);
    wl_list_remove(&s->link);
    struct wl_resource *cb, *t; wl_resource_for_each_safe(cb, t, &s->frames) { wl_resource_destroy(cb); }
    free(s); redraw();
}
static void s_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void s_attach(struct wl_client *c, struct wl_resource *r, struct wl_resource *buf, int32_t x, int32_t y) { struct surf *s = wl_resource_get_user_data(r); s->pending_buf = buf; s->has_pending = 1; }
static void s_damage(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y, int32_t w, int32_t h) {}
static void frame_cb_destroy(struct wl_resource *r) { wl_list_remove(wl_resource_get_link(r)); }
static void s_frame(struct wl_client *c, struct wl_resource *r, uint32_t id) {
    struct surf *s = wl_resource_get_user_data(r);
    struct wl_resource *cb = wl_resource_create(c, &wl_callback_interface, 1, id);
    if (!cb) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(cb, NULL, NULL, frame_cb_destroy);
    wl_list_insert(s->frames.prev, wl_resource_get_link(cb));
}
static void s_noop_region(struct wl_client *c, struct wl_resource *r, struct wl_resource *reg) {}
static void s_commit(struct wl_client *c, struct wl_resource *r) {
    struct surf *s = wl_resource_get_user_data(r);
    if (s->has_pending) {
        if (s->buf) wl_buffer_send_release(s->buf);
        s->buf = s->pending_buf; s->pending_buf = NULL; s->has_pending = 0;
        if (s->buf) { struct wl_shm_buffer *sb = wl_shm_buffer_get(s->buf); if (sb) { s->w = wl_shm_buffer_get_width(sb); s->h = wl_shm_buffer_get_height(sb); } }
        if (s->buf && s->top && !s->mapped) { s->mapped = 1; s->x = next_x; s->y = next_y; next_x += 30; next_y += 30; if (next_x > W / 2) next_x = 40, next_y = 40; }
    }
    redraw();
    struct wl_resource *cb, *t;
    uint32_t now = (uint32_t)(wl_display_next_serial(dpy));
    wl_resource_for_each_safe(cb, t, &s->frames) { wl_callback_send_done(cb, now); wl_resource_destroy(cb); }
}
static void s_noop_i(struct wl_client *c, struct wl_resource *r, int32_t v) {}
static void s_damage_buffer(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y, int32_t w, int32_t h) {}
static void s_offset(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y) {}
static const struct wl_surface_interface surface_impl = { s_destroy, s_attach, s_damage, s_frame, s_noop_region, s_noop_region, s_commit, s_noop_i, s_noop_i, s_damage_buffer, s_offset };
static void comp_create_surface(struct wl_client *c, struct wl_resource *r, uint32_t id) {
    struct surf *s = calloc(1, sizeof *s);
    s->res = wl_resource_create(c, &wl_surface_interface, wl_resource_get_version(r), id);
    if (!s->res) { free(s); wl_client_post_no_memory(c); return; }
    wl_list_init(&s->frames);
    wl_resource_set_implementation(s->res, &surface_impl, s, surf_destroy_res);
    wl_list_insert(surfaces.prev, &s->link);
}
static void region_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void region_rect(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y, int32_t w, int32_t h) {}
static const struct wl_region_interface region_impl = { region_destroy, region_rect, region_rect };
static void comp_create_region(struct wl_client *c, struct wl_resource *r, uint32_t id) {
    struct wl_resource *rr = wl_resource_create(c, &wl_region_interface, wl_resource_get_version(r), id);
    if (!rr) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(rr, &region_impl, NULL, NULL);
}
static const struct wl_compositor_interface compositor_impl = { comp_create_surface, comp_create_region };
static void bind_compositor(struct wl_client *c, void *d, uint32_t v, uint32_t id) {
    struct wl_resource *r = wl_resource_create(c, &wl_compositor_interface, v > 4 ? 4 : v, id);
    if (!r) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(r, &compositor_impl, NULL, NULL);
}

/* ---- wl_output / wl_seat ---- */
static void out_release(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static const struct wl_output_interface output_impl = { out_release };
static void bind_output(struct wl_client *c, void *d, uint32_t v, uint32_t id) {
    struct wl_resource *r = wl_resource_create(c, &wl_output_interface, v > 3 ? 3 : v, id);
    if (!r) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(r, &output_impl, NULL, NULL);
    wl_output_send_geometry(r, 0, 0, 270, 160, WL_OUTPUT_SUBPIXEL_UNKNOWN, "Sprint", "Linux display", WL_OUTPUT_TRANSFORM_NORMAL);
    wl_output_send_mode(r, WL_OUTPUT_MODE_CURRENT | WL_OUTPUT_MODE_PREFERRED, W, H, 60000);
    if (v >= 2) wl_output_send_done(r);
}
static void seat_noop(struct wl_client *c, struct wl_resource *r, uint32_t id) {}
static void seat_release(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static const struct wl_seat_interface seat_impl = { seat_noop, seat_noop, seat_noop, seat_release };
static void bind_seat(struct wl_client *c, void *d, uint32_t v, uint32_t id) {
    struct wl_resource *r = wl_resource_create(c, &wl_seat_interface, v > 5 ? 5 : v, id);
    if (!r) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(r, &seat_impl, NULL, NULL);
    wl_seat_send_capabilities(r, 0);
}

/* ---- xdg_shell ---- */
static void top_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void top_destroyed(struct wl_resource *r) { struct surf *s = wl_resource_get_user_data(r); if (s) { s->top = NULL; s->mapped = 0; redraw(); } }
static void top_noop_s(struct wl_client *c, struct wl_resource *r, const char *s) {}
static void top_set_parent(struct wl_client *c, struct wl_resource *r, struct wl_resource *p) {}
static void top_show_menu(struct wl_client *c, struct wl_resource *r, struct wl_resource *seat, uint32_t serial, int32_t x, int32_t y) {}
static void top_move(struct wl_client *c, struct wl_resource *r, struct wl_resource *seat, uint32_t serial) {}
static void top_resize(struct wl_client *c, struct wl_resource *r, struct wl_resource *seat, uint32_t serial, uint32_t edges) {}
static void top_size(struct wl_client *c, struct wl_resource *r, int32_t w, int32_t h) {}
static void top_void(struct wl_client *c, struct wl_resource *r) {}
static void top_output(struct wl_client *c, struct wl_resource *r, struct wl_resource *o) {}
static const struct xdg_toplevel_interface toplevel_impl = { top_destroy, top_set_parent, top_noop_s, top_noop_s, top_show_menu, top_move, top_resize, top_size, top_size, top_void, top_void, top_output, top_void, top_void };
static void xs_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void xs_get_toplevel(struct wl_client *c, struct wl_resource *r, uint32_t id) {
    struct surf *s = wl_resource_get_user_data(r);
    struct wl_resource *t = wl_resource_create(c, &xdg_toplevel_interface, wl_resource_get_version(r), id);
    if (!t) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(t, &toplevel_impl, s, top_destroyed);
    s->top = t;
    struct wl_array states; wl_array_init(&states);
    xdg_toplevel_send_configure(t, 0, 0, &states);
    wl_array_release(&states);
    xdg_surface_send_configure(r, ++s->serial);
}
static void xs_get_popup(struct wl_client *c, struct wl_resource *r, uint32_t id, struct wl_resource *p, struct wl_resource *pos) { wl_resource_post_error(r, XDG_WM_BASE_ERROR_ROLE, "popups are not supported yet"); }
static void xs_geometry(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y, int32_t w, int32_t h) {}
static void xs_ack(struct wl_client *c, struct wl_resource *r, uint32_t serial) {}
static const struct xdg_surface_interface xdg_surface_impl = { xs_destroy, xs_get_toplevel, xs_get_popup, xs_geometry, xs_ack };
static void xdg_surface_gone(struct wl_resource *r) { struct surf *s = wl_resource_get_user_data(r); if (s) s->xdg = NULL; }
static void wm_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void wm_create_positioner(struct wl_client *c, struct wl_resource *r, uint32_t id) { wl_resource_post_error(r, XDG_WM_BASE_ERROR_ROLE, "positioners are not supported yet"); }
static void wm_get_xdg_surface(struct wl_client *c, struct wl_resource *r, uint32_t id, struct wl_resource *surface) {
    struct surf *s = wl_resource_get_user_data(surface);
    struct wl_resource *x = wl_resource_create(c, &xdg_surface_interface, wl_resource_get_version(r), id);
    if (!x) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(x, &xdg_surface_impl, s, xdg_surface_gone);
    s->xdg = x;
}
static void wm_pong(struct wl_client *c, struct wl_resource *r, uint32_t serial) {}
static const struct xdg_wm_base_interface wm_impl = { wm_destroy, wm_create_positioner, wm_get_xdg_surface, wm_pong };
static void bind_wm(struct wl_client *c, void *d, uint32_t v, uint32_t id) {
    struct wl_resource *r = wl_resource_create(c, &xdg_wm_base_interface, v > 3 ? 3 : v, id);
    if (!r) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(r, &wm_impl, NULL, NULL);
}

int main(void) {
    const char *sc = getenv("WL_SCREEN"); if (!sc) sc = "/dev/shm/Wayland_screen0";
    if (getenv("WL_W")) W = atoi(getenv("WL_W"));
    if (getenv("WL_H")) H = atoi(getenv("WL_H"));
    const char *gw = getenv("WL_GLWIN");     /* WL_GLWIN=/dev/shm/glwin1: show the screen as a desktop window (header + pixels from byte 16384) */
    if (gw) sc = gw;
    size_t off = gw ? 16384 : 0;
    int fd = open(sc, O_RDWR | O_CREAT, 0644);
    if (fd < 0 || ftruncate(fd, (off_t)(off + (size_t)W * H * 4))) { perror("screen"); return 1; }
    void *map = mmap(NULL, off + (size_t)W * H * 4, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) { perror("mmap"); return 1; }
    fb = (uint32_t *)((char *)map + off);
    if (gw) { glhdr = map; glhdr[1] = W; glhdr[2] = H; glhdr[3] = 0; glhdr[4] = 0; __sync_synchronize(); glhdr[0] = 0x57474C53; }
    wl_list_init(&surfaces);
    dpy = wl_display_create();
    const char *sock = getenv("WL_SOCKET"); if (!sock) sock = "wayland-0";
    if (wl_display_add_socket(dpy, sock)) { fprintf(stderr, "sp-wlcomp: cannot add socket %s (XDG_RUNTIME_DIR=%s)\n", sock, getenv("XDG_RUNTIME_DIR")); return 1; }
    wl_display_init_shm(dpy);
    wl_display_add_shm_format(dpy, WL_SHM_FORMAT_ARGB8888);
    wl_global_create(dpy, &wl_compositor_interface, 4, NULL, bind_compositor);
    wl_global_create(dpy, &wl_output_interface, 3, NULL, bind_output);
    wl_global_create(dpy, &wl_seat_interface, 5, NULL, bind_seat);
    wl_global_create(dpy, &xdg_wm_base_interface, 3, NULL, bind_wm);
    redraw();
    fprintf(stderr, "sp-wlcomp: serving %s on %s, screen %s %dx%d\n", sock, getenv("XDG_RUNTIME_DIR"), sc, W, H);
    wl_display_run(dpy);
    return 0;
}
