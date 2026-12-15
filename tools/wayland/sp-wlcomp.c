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
#include <time.h>
#include <xkbcommon/xkbcommon.h>
#include <linux/input-event-codes.h>
#include <wayland-server.h>
#include "xdg-shell-server-protocol.h"

static int W = 1024, H = 600;
static uint32_t *fb;
static uint64_t *glhdr;                   /* WL_GLWIN: the desktop's game-window header (see guid.sp, GLView) */
static struct wl_display *dpy;
static struct wl_list surfaces;           /* struct surf, bottom to top */
static int next_x = 40, next_y = 40;
struct surf; static struct surf *ptr_focus, *kb_focus;

#include "linux-dmabuf-unstable-v1-server-protocol.h"
#include <drm/drm_fourcc.h>
#include <sys/ioctl.h>
struct dbuf { int w, h, fmt, stride, offset, fd; size_t size; void *map; };
static void dbuf_destroy_req(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static const struct wl_buffer_interface dbuf_buffer_impl = { dbuf_destroy_req };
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
    struct surf *parent;                  /* a subsurface's or popup's parent surface */
    int is_sub, is_popup, sub_x, sub_y;   /* subsurface position / popup position, relative to the parent's origin */
    struct wl_resource *popup;            /* xdg_popup */
};
static int abs_x(struct surf *s) { return (s->is_sub || s->is_popup) && s->parent ? abs_x(s->parent) + s->sub_x : s->x; }
static int abs_y(struct surf *s) { return (s->is_sub || s->is_popup) && s->parent ? abs_y(s->parent) + s->sub_y : s->y; }
static int surf_visible(struct surf *s) {
    if (!s->buf) return 0;
    if (s->is_sub || s->is_popup) return s->parent && surf_visible(s->parent);
    return s->mapped;
}
static void redraw(void) {
    for (int i = 0; i < W * H; i++) fb[i] = 0xff203a5c;      /* desktop colour */
    struct surf *s;
    wl_list_for_each(s, &surfaces, link) {
        if (!surf_visible(s)) continue;
        int ox = abs_x(s), oy = abs_y(s);
        struct wl_shm_buffer *sb = wl_shm_buffer_get(s->buf);
        struct dbuf *db = (!sb && wl_resource_instance_of(s->buf, &wl_buffer_interface, &dbuf_buffer_impl)) ? wl_resource_get_user_data(s->buf) : NULL;
        if (!sb && !db) continue;
        int bw, bh, st; uint32_t fmt; uint8_t *src;
        if (sb) {
            bw = wl_shm_buffer_get_width(sb); bh = wl_shm_buffer_get_height(sb); st = wl_shm_buffer_get_stride(sb);
            fmt = wl_shm_buffer_get_format(sb);
            wl_shm_buffer_begin_access(sb);
            src = wl_shm_buffer_get_data(sb);
        } else {
            if (!db->map && (db->map = mmap(NULL, db->size, PROT_READ, MAP_SHARED, db->fd, 0)) == MAP_FAILED) { db->map = NULL; continue; }
            struct { uint64_t flags; } sy = { 1 | 0 };        /* DMA_BUF_SYNC_START | READ: the kernel pulls what the GPU drew into the shared pages */
            ioctl(db->fd, 0x40086200, &sy);
            bw = db->w; bh = db->h; st = db->stride; fmt = db->fmt; src = (uint8_t *)db->map + db->offset;
        }
        for (int y = 0; y < bh; y++) {
            int dy = oy + y; if (dy < 0 || dy >= H) continue;
            uint32_t *row = (uint32_t *)(src + (size_t)y * st);
            for (int x = 0; x < bw; x++) {
                int dx = ox + x; if (dx < 0 || dx >= W) continue;
                uint32_t p = row[x];
                if (fmt == WL_SHM_FORMAT_ARGB8888) {
                    uint32_t a = p >> 24, d = fb[dy * W + dx];
                    uint32_t r = (((p >> 16) & 255) * a + ((d >> 16) & 255) * (255 - a)) / 255, g = (((p >> 8) & 255) * a + ((d >> 8) & 255) * (255 - a)) / 255, bl = ((p & 255) * a + (d & 255) * (255 - a)) / 255;
                    fb[dy * W + dx] = 0xff000000 | r << 16 | g << 8 | bl;
                } else fb[dy * W + dx] = 0xff000000 | (p & 0xffffff);
            }
        }
        if (db) { struct { uint64_t flags; } sy = { 1 | 4 }; ioctl(db->fd, 0x40086200, &sy); }
        if (sb) wl_shm_buffer_end_access(sb);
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
    if (s == ptr_focus) ptr_focus = NULL;
    if (s == kb_focus) kb_focus = NULL;
    { struct surf *o; wl_list_for_each(o, &surfaces, link) if (o->parent == s) o->parent = NULL; }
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
        if (s->buf) { struct wl_shm_buffer *sb = wl_shm_buffer_get(s->buf); if (sb) { s->w = wl_shm_buffer_get_width(sb); s->h = wl_shm_buffer_get_height(sb); } else if (wl_resource_instance_of(s->buf, &wl_buffer_interface, &dbuf_buffer_impl)) { struct dbuf *d = wl_resource_get_user_data(s->buf); s->w = d->w; s->h = d->h; } }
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
static struct wl_list pointers, keyboards;   /* wl_resource links */
static int px = -1, py = -1;
static struct xkb_context *xctx; static struct xkb_keymap *xmap; static struct xkb_state *xst;
static int keymap_fd = -1; static size_t keymap_size;
static uint32_t now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }

static struct surf *surf_at(int x, int y) {
    struct surf *s, *hit = NULL;
    wl_list_for_each(s, &surfaces, link) if (surf_visible(s) && x >= abs_x(s) && y >= abs_y(s) && x < abs_x(s) + s->w && y < abs_y(s) + s->h) hit = s;   /* the last one is on top */
    return hit;
}
static void send_mods(struct wl_resource *kb) {
    wl_keyboard_send_modifiers(kb, wl_display_next_serial(dpy), xkb_state_serialize_mods(xst, XKB_STATE_MODS_DEPRESSED), xkb_state_serialize_mods(xst, XKB_STATE_MODS_LATCHED),
                               xkb_state_serialize_mods(xst, XKB_STATE_MODS_LOCKED), xkb_state_serialize_layout(xst, XKB_STATE_LAYOUT_EFFECTIVE));
}
static void set_kb_focus(struct surf *s) {
    if (s == kb_focus) return;
    struct wl_resource *r;
    if (kb_focus) wl_resource_for_each(r, &keyboards) if (wl_resource_get_client(r) == wl_resource_get_client(kb_focus->res)) wl_keyboard_send_leave(r, wl_display_next_serial(dpy), kb_focus->res);
    kb_focus = s;
    if (s) wl_resource_for_each(r, &keyboards) if (wl_resource_get_client(r) == wl_resource_get_client(s->res)) {
        struct wl_array keys; wl_array_init(&keys);
        wl_keyboard_send_enter(r, wl_display_next_serial(dpy), s->res, &keys); wl_array_release(&keys); send_mods(r);
    }
}
static void set_ptr_focus(struct surf *s) {
    struct wl_resource *r;
    if (s == ptr_focus) return;
    if (ptr_focus) wl_resource_for_each(r, &pointers) if (wl_resource_get_client(r) == wl_resource_get_client(ptr_focus->res)) { wl_pointer_send_leave(r, wl_display_next_serial(dpy), ptr_focus->res); if (wl_resource_get_version(r) >= 5) wl_pointer_send_frame(r); }
    ptr_focus = s;
    if (s) wl_resource_for_each(r, &pointers) if (wl_resource_get_client(r) == wl_resource_get_client(s->res)) { wl_pointer_send_enter(r, wl_display_next_serial(dpy), s->res, wl_fixed_from_int(px - abs_x(s)), wl_fixed_from_int(py - abs_y(s))); if (wl_resource_get_version(r) >= 5) wl_pointer_send_frame(r); }
}
static void each_ptr(struct surf *s, int ev, uint32_t a, uint32_t b, int32_t c) {
    struct wl_resource *r;
    if (!s) return;
    wl_resource_for_each(r, &pointers) if (wl_resource_get_client(r) == wl_resource_get_client(s->res)) {
        uint32_t t = now_ms();
        if (ev == 0) wl_pointer_send_motion(r, t, wl_fixed_from_int(px - abs_x(s)), wl_fixed_from_int(py - abs_y(s)));
        else if (ev == 1) wl_pointer_send_button(r, wl_display_next_serial(dpy), t, a, b);
        else if (ev == 2) wl_pointer_send_axis(r, t, WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_int(c));
        if (wl_resource_get_version(r) >= 5) wl_pointer_send_frame(r);
    }
}
/* the desktop's key events are PS/2 set 1 scan codes (| 0x100 when extended); Wayland wants Linux input codes */
static int evdev_of(int sc) {
    if (!(sc & 0x100)) return sc;
    switch (sc & 0xff) {
        case 0x1c: return KEY_KPENTER; case 0x1d: return KEY_RIGHTCTRL; case 0x35: return KEY_KPSLASH; case 0x38: return KEY_RIGHTALT; case 0x47: return KEY_HOME;
        case 0x48: return KEY_UP; case 0x49: return KEY_PAGEUP; case 0x4b: return KEY_LEFT; case 0x4d: return KEY_RIGHT; case 0x4f: return KEY_END; case 0x50: return KEY_DOWN;
        case 0x51: return KEY_PAGEDOWN; case 0x52: return KEY_INSERT; case 0x53: return KEY_DELETE; case 0x5b: return KEY_LEFTMETA; case 0x5c: return KEY_RIGHTMETA;
    }
    return 0;
}
static void on_event(int64_t t, int64_t a, int64_t b) {
    if (t == 6 || t == 2) {            /* pointer position (window coordinates) */
        if (t == 6) { px = (int)a; py = (int)b; } else { px += (int)a; py += (int)b; }
        struct surf *s = surf_at(px, py);
        set_ptr_focus(s); each_ptr(s, 0, 0, 0, 0);
    } else if (t == 3) {               /* button: 0 left, 1 right, 2 middle; b down */
        struct surf *s = surf_at(px, py);
        if (b && s) set_kb_focus(s);
        each_ptr(ptr_focus, 1, a == 0 ? BTN_LEFT : (a == 1 ? BTN_RIGHT : BTN_MIDDLE), b ? WL_POINTER_BUTTON_STATE_PRESSED : WL_POINTER_BUTTON_STATE_RELEASED, 0);
    } else if (t == 4) {
        each_ptr(ptr_focus, 2, 0, 0, (int)(a * 10));
    } else if (t == 1) {               /* key */
        int code = evdev_of((int)a); struct wl_resource *r;
        if (!code) return;
        if (!kb_focus) { struct surf *s, *top = NULL; wl_list_for_each(s, &surfaces, link) if (s->mapped && s->buf && !s->is_sub && !s->is_popup) top = s; set_kb_focus(top); }
        xkb_state_update_key(xst, code + 8, b ? XKB_KEY_DOWN : XKB_KEY_UP);
        if (kb_focus) wl_resource_for_each(r, &keyboards) if (wl_resource_get_client(r) == wl_resource_get_client(kb_focus->res)) {
            wl_keyboard_send_key(r, wl_display_next_serial(dpy), now_ms(), code, b ? WL_KEYBOARD_KEY_STATE_PRESSED : WL_KEYBOARD_KEY_STATE_RELEASED); send_mods(r);
        }
    }
}
static int64_t ring_read;
static struct wl_event_source *ring_timer;
static int poll_ring(void *d) {
    if (glhdr) {
        volatile int64_t *h = (volatile int64_t *)glhdr; int64_t wr = h[5];
        while (ring_read < wr) { volatile int64_t *e = h + 8 + (ring_read & 255) * 4; int64_t t = e[0], a = e[1], b = e[2]; ++ring_read; on_event(t, a, b); }
        h[6] = ring_read;
    }
    wl_event_source_timer_update(ring_timer, 10);
    return 0;
}
static void kb_release(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static const struct wl_keyboard_interface keyboard_impl = { kb_release };
static void ptr_set_cursor(struct wl_client *c, struct wl_resource *r, uint32_t serial, struct wl_resource *s, int32_t x, int32_t y) {}
static const struct wl_pointer_interface pointer_impl = { ptr_set_cursor, kb_release };
static void dev_gone(struct wl_resource *r) { wl_list_remove(wl_resource_get_link(r)); }
static void seat_get_pointer(struct wl_client *c, struct wl_resource *r, uint32_t id) {
    struct wl_resource *p = wl_resource_create(c, &wl_pointer_interface, wl_resource_get_version(r), id);
    if (!p) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(p, &pointer_impl, NULL, dev_gone); wl_list_insert(&pointers, wl_resource_get_link(p));
}
static void seat_get_keyboard(struct wl_client *c, struct wl_resource *r, uint32_t id) {
    struct wl_resource *k = wl_resource_create(c, &wl_keyboard_interface, wl_resource_get_version(r), id);
    if (!k) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(k, &keyboard_impl, NULL, dev_gone); wl_list_insert(&keyboards, wl_resource_get_link(k));
    wl_keyboard_send_keymap(k, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, keymap_fd, keymap_size);
    if (wl_resource_get_version(k) >= 4) wl_keyboard_send_repeat_info(k, 25, 600);
}
static void seat_get_touch(struct wl_client *c, struct wl_resource *r, uint32_t id) { wl_resource_post_error(r, WL_SEAT_ERROR_MISSING_CAPABILITY, "no touch"); }
static void seat_release(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static const struct wl_seat_interface seat_impl = { seat_get_pointer, seat_get_keyboard, seat_get_touch, seat_release };
static void bind_seat(struct wl_client *c, void *d, uint32_t v, uint32_t id) {
    struct wl_resource *r = wl_resource_create(c, &wl_seat_interface, v > 5 ? 5 : v, id);
    if (!r) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(r, &seat_impl, NULL, NULL);
    wl_seat_send_capabilities(r, WL_SEAT_CAPABILITY_POINTER | WL_SEAT_CAPABILITY_KEYBOARD);
    if (v >= 2) wl_seat_send_name(r, "seat0");
}
static void init_keymap(void) {
    xctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    struct xkb_rule_names rn = { 0 };
    xmap = xctx ? xkb_keymap_new_from_names(xctx, &rn, XKB_KEYMAP_COMPILE_NO_FLAGS) : NULL;
    if (!xmap) { fprintf(stderr, "sp-wlcomp: no keymap (xkb data missing?)\n"); exit(1); }
    xst = xkb_state_new(xmap);
    char *txt = xkb_keymap_get_as_string(xmap, XKB_KEYMAP_FORMAT_TEXT_V1);
    keymap_size = strlen(txt) + 1;
    keymap_fd = memfd_create("wlkeymap", 0);
    if (keymap_fd < 0 || ftruncate(keymap_fd, keymap_size) || write(keymap_fd, txt, keymap_size) != (ssize_t)keymap_size) { perror("keymap"); exit(1); }
    free(txt);
}

/* ---- xdg_shell ---- */
static void top_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void top_destroyed(struct wl_resource *r) { struct surf *s = wl_resource_get_user_data(r); if (s) { s->top = NULL; s->mapped = 0; redraw(); } }
static void top_noop_s(struct wl_client *c, struct wl_resource *r, const char *s) {}
static void top_title(struct wl_client *c, struct wl_resource *r, const char *t) {      /* the desktop shows it in the window's title bar (byte 12288 of the game-window file) */
    if (!glhdr) return;
    char *dst = (char *)glhdr + 12288; size_t n = strlen(t); if (n > 100) n = 100;
    memcpy(dst, t, n); dst[n] = 0;
}
static void top_set_parent(struct wl_client *c, struct wl_resource *r, struct wl_resource *p) {}
static void top_show_menu(struct wl_client *c, struct wl_resource *r, struct wl_resource *seat, uint32_t serial, int32_t x, int32_t y) {}
static void top_move(struct wl_client *c, struct wl_resource *r, struct wl_resource *seat, uint32_t serial) {}
static void top_resize(struct wl_client *c, struct wl_resource *r, struct wl_resource *seat, uint32_t serial, uint32_t edges) {}
static void top_size(struct wl_client *c, struct wl_resource *r, int32_t w, int32_t h) {}
static void top_void(struct wl_client *c, struct wl_resource *r) {}
static void top_output(struct wl_client *c, struct wl_resource *r, struct wl_resource *o) {}
static const struct xdg_toplevel_interface toplevel_impl = { top_destroy, top_set_parent, top_title, top_noop_s, top_show_menu, top_move, top_resize, top_size, top_size, top_void, top_void, top_output, top_void, top_void };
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
/* xdg_positioner / xdg_popup: the popup's place is worked out from the anchor rectangle, the anchor, the gravity and the offset (constraints are not adjusted) */
struct positioner { int w, h, ax, ay, aw, ah, anchor, gravity, ox, oy; };
static void pos_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void pos_gone(struct wl_resource *r) { free(wl_resource_get_user_data(r)); }
static void pos_size(struct wl_client *c, struct wl_resource *r, int32_t w, int32_t h) { struct positioner *p = wl_resource_get_user_data(r); p->w = w; p->h = h; }
static void pos_rect(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y, int32_t w, int32_t h) { struct positioner *p = wl_resource_get_user_data(r); p->ax = x; p->ay = y; p->aw = w; p->ah = h; }
static void pos_anchor(struct wl_client *c, struct wl_resource *r, uint32_t a) { struct positioner *p = wl_resource_get_user_data(r); p->anchor = (int)a; }
static void pos_gravity(struct wl_client *c, struct wl_resource *r, uint32_t g) { struct positioner *p = wl_resource_get_user_data(r); p->gravity = (int)g; }
static void pos_u32(struct wl_client *c, struct wl_resource *r, uint32_t v) {}
static void pos_offset(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y) { struct positioner *p = wl_resource_get_user_data(r); p->ox = x; p->oy = y; }
static void pos_void(struct wl_client *c, struct wl_resource *r) {}
static void pos_psize(struct wl_client *c, struct wl_resource *r, int32_t w, int32_t h) {}
static void pos_pcfg(struct wl_client *c, struct wl_resource *r, uint32_t s) {}
static const struct xdg_positioner_interface positioner_impl = { pos_destroy, pos_size, pos_rect, pos_anchor, pos_gravity, pos_u32, pos_offset, pos_void, pos_psize, pos_pcfg };
/* XDG_POSITIONER_ANCHOR / GRAVITY: 0 none, 1 top, 2 bottom, 3 left, 4 right, 5 top_left, 6 bottom_left, 7 top_right, 8 bottom_right */
static void place_popup(struct positioner *p, int *x, int *y) {
    int a = p->anchor, g = p->gravity;
    int px = p->ax + p->aw / 2, py = p->ay + p->ah / 2;
    if (a == 3 || a == 5 || a == 6) px = p->ax; else if (a == 4 || a == 7 || a == 8) px = p->ax + p->aw;
    if (a == 1 || a == 5 || a == 7) py = p->ay; else if (a == 2 || a == 6 || a == 8) py = p->ay + p->ah;
    int x0 = px, y0 = py;
    if (g == 3 || g == 5 || g == 6) x0 = px - p->w; else if (g == 4 || g == 7 || g == 8) x0 = px; else x0 = px - p->w / 2;
    if (g == 1 || g == 5 || g == 7) y0 = py - p->h; else if (g == 2 || g == 6 || g == 8) y0 = py; else y0 = py - p->h / 2;
    *x = x0 + p->ox; *y = y0 + p->oy;
}
static void popup_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void popup_grab(struct wl_client *c, struct wl_resource *r, struct wl_resource *seat, uint32_t serial) {}
static void popup_reposition(struct wl_client *c, struct wl_resource *r, struct wl_resource *pos, uint32_t token) {
    struct surf *s = wl_resource_get_user_data(r); struct positioner *p = wl_resource_get_user_data(pos);
    if (!s || !p) return;
    place_popup(p, &s->sub_x, &s->sub_y);
    xdg_popup_send_repositioned(r, token);
    xdg_popup_send_configure(r, s->sub_x, s->sub_y, p->w, p->h);
    if (s->xdg) xdg_surface_send_configure(s->xdg, ++s->serial);
    redraw();
}
static const struct xdg_popup_interface popup_impl = { popup_destroy, popup_grab, popup_reposition };
static void popup_gone(struct wl_resource *r) { struct surf *s = wl_resource_get_user_data(r); if (s) { s->popup = NULL; s->is_popup = 0; redraw(); } }
static void xs_get_popup(struct wl_client *c, struct wl_resource *r, uint32_t id, struct wl_resource *parent, struct wl_resource *pos) {
    struct surf *s = wl_resource_get_user_data(r);
    struct surf *ps = parent ? wl_resource_get_user_data(parent) : NULL;
    struct positioner *p = wl_resource_get_user_data(pos);
    struct wl_resource *pr = wl_resource_create(c, &xdg_popup_interface, wl_resource_get_version(r), id);
    if (!pr) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(pr, &popup_impl, s, popup_gone);
    s->popup = pr; s->is_popup = 1; s->parent = ps;
    place_popup(p, &s->sub_x, &s->sub_y);
    xdg_popup_send_configure(pr, s->sub_x, s->sub_y, p->w, p->h);
    xdg_surface_send_configure(r, ++s->serial);
}
static void xs_geometry(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y, int32_t w, int32_t h) {}
static void xs_ack(struct wl_client *c, struct wl_resource *r, uint32_t serial) {}
static const struct xdg_surface_interface xdg_surface_impl = { xs_destroy, xs_get_toplevel, xs_get_popup, xs_geometry, xs_ack };
static void xdg_surface_gone(struct wl_resource *r) { struct surf *s = wl_resource_get_user_data(r); if (s) s->xdg = NULL; }
static void wm_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void wm_create_positioner(struct wl_client *c, struct wl_resource *r, uint32_t id) {
    struct positioner *p = calloc(1, sizeof *p);
    struct wl_resource *pr = wl_resource_create(c, &xdg_positioner_interface, wl_resource_get_version(r), id);
    if (!pr) { free(p); wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(pr, &positioner_impl, p, pos_gone);
}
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

/* ---- wl_subcompositor: a subsurface is drawn at its position inside the parent (applied at once: sync and desync behave alike) ---- */
static void sub_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void sub_gone(struct wl_resource *r) { struct surf *s = wl_resource_get_user_data(r); if (s) { s->is_sub = 0; redraw(); } }
static void sub_pos(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y) { struct surf *s = wl_resource_get_user_data(r); if (s) { s->sub_x = x; s->sub_y = y; } }
static void sub_above(struct wl_client *c, struct wl_resource *r, struct wl_resource *sib) { struct surf *s = wl_resource_get_user_data(r), *o = wl_resource_get_user_data(sib); if (s && o && s != o) { wl_list_remove(&s->link); wl_list_insert(&o->link, &s->link); } }
static void sub_below(struct wl_client *c, struct wl_resource *r, struct wl_resource *sib) { struct surf *s = wl_resource_get_user_data(r), *o = wl_resource_get_user_data(sib); if (s && o && s != o) { wl_list_remove(&s->link); wl_list_insert(o->link.prev, &s->link); } }
static void sub_void(struct wl_client *c, struct wl_resource *r) {}
static const struct wl_subsurface_interface subsurface_impl = { sub_destroy, sub_pos, sub_above, sub_below, sub_void, sub_void };
static void subc_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void subc_get(struct wl_client *c, struct wl_resource *r, uint32_t id, struct wl_resource *surface, struct wl_resource *parent) {
    struct surf *s = wl_resource_get_user_data(surface), *p = wl_resource_get_user_data(parent);
    struct wl_resource *sr = wl_resource_create(c, &wl_subsurface_interface, wl_resource_get_version(r), id);
    if (!sr) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(sr, &subsurface_impl, s, sub_gone);
    s->is_sub = 1; s->parent = p;
}
static const struct wl_subcompositor_interface subc_impl = { subc_destroy, subc_get };
static void bind_subc(struct wl_client *c, void *d, uint32_t v, uint32_t id) {
    struct wl_resource *r = wl_resource_create(c, &wl_subcompositor_interface, 1, id);
    if (!r) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(r, &subc_impl, NULL, NULL);
}

/* ---- wl_data_device_manager: accepted so that clients start; there is no clipboard or drag and drop yet ---- */
static void dsrc_offer(struct wl_client *c, struct wl_resource *r, const char *m) {}
static void dsrc_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void dsrc_actions(struct wl_client *c, struct wl_resource *r, uint32_t a) {}
static const struct wl_data_source_interface dsrc_impl = { dsrc_offer, dsrc_destroy, dsrc_actions };
static void ddev_drag(struct wl_client *c, struct wl_resource *r, struct wl_resource *src, struct wl_resource *origin, struct wl_resource *icon, uint32_t serial) {}
static void ddev_sel(struct wl_client *c, struct wl_resource *r, struct wl_resource *src, uint32_t serial) {}
static void ddev_release(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static const struct wl_data_device_interface ddev_impl = { ddev_drag, ddev_sel, ddev_release };
static void ddm_create_source(struct wl_client *c, struct wl_resource *r, uint32_t id) {
    struct wl_resource *x = wl_resource_create(c, &wl_data_source_interface, wl_resource_get_version(r), id);
    if (!x) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(x, &dsrc_impl, NULL, NULL);
}
static void ddm_get_device(struct wl_client *c, struct wl_resource *r, uint32_t id, struct wl_resource *seat) {
    struct wl_resource *x = wl_resource_create(c, &wl_data_device_interface, wl_resource_get_version(r), id);
    if (!x) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(x, &ddev_impl, NULL, NULL);
}
static const struct wl_data_device_manager_interface ddm_impl = { ddm_create_source, ddm_get_device };
static void bind_ddm(struct wl_client *c, void *d, uint32_t v, uint32_t id) {
    struct wl_resource *r = wl_resource_create(c, &wl_data_device_manager_interface, v > 3 ? 3 : v, id);
    if (!r) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(r, &ddm_impl, NULL, NULL);
}

/* ---- zwp_linux_dmabuf_v1 (linear XRGB8888/ARGB8888 buffers; the compositor mmap()s them and copies, so a client that renders into a GBM buffer or a GPU resource shows up) ---- */
struct dparams { int fd, offset, stride, used; };
static void dbuf_gone(struct wl_resource *r) { struct dbuf *d = wl_resource_get_user_data(r); if (d->map) munmap(d->map, d->size); close(d->fd); free(d); }
static void dp_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void dp_gone(struct wl_resource *r) { struct dparams *p = wl_resource_get_user_data(r); if (p->fd >= 0) close(p->fd); free(p); }
static void dp_add(struct wl_client *c, struct wl_resource *r, int32_t fd, uint32_t plane, uint32_t offset, uint32_t stride, uint32_t mhi, uint32_t mlo) {
    struct dparams *p = wl_resource_get_user_data(r);
    if (plane != 0 || p->fd >= 0) { close(fd); wl_resource_post_error(r, ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_PLANE_IDX, "only plane 0"); return; }
    p->fd = fd; p->offset = offset; p->stride = stride;
}
static void dp_make(struct wl_client *c, struct wl_resource *r, uint32_t id, int32_t w, int32_t h, uint32_t fmt, uint32_t flags, int immed) {
    struct dparams *p = wl_resource_get_user_data(r);
    if (p->used) { wl_resource_post_error(r, ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_ALREADY_USED, "already used"); return; }
    p->used = 1;
    if (p->fd < 0) { wl_resource_post_error(r, ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_INCOMPLETE, "no plane"); return; }
    if ((fmt != DRM_FORMAT_XRGB8888 && fmt != DRM_FORMAT_ARGB8888) || w <= 0 || h <= 0 || (flags & ~0u)) goto fail;
    struct dbuf *d = calloc(1, sizeof *d);
    d->w = w; d->h = h; d->fmt = fmt == DRM_FORMAT_ARGB8888 ? WL_SHM_FORMAT_ARGB8888 : WL_SHM_FORMAT_XRGB8888;
    d->stride = p->stride; d->offset = p->offset; d->fd = p->fd; p->fd = -1;
    d->size = (size_t)d->offset + (size_t)d->stride * h;
    struct wl_resource *b = wl_resource_create(c, &wl_buffer_interface, 1, id);
    if (!b) { close(d->fd); free(d); wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(b, &dbuf_buffer_impl, d, dbuf_gone);
    if (!immed) zwp_linux_buffer_params_v1_send_created(r, b);
    return;
fail:
    if (immed) wl_resource_post_error(r, ZWP_LINUX_BUFFER_PARAMS_V1_ERROR_INVALID_FORMAT, "unsupported format");
    else zwp_linux_buffer_params_v1_send_failed(r);
}
static void dp_create(struct wl_client *c, struct wl_resource *r, int32_t w, int32_t h, uint32_t fmt, uint32_t flags) { dp_make(c, r, 0, w, h, fmt, flags, 0); }
static void dp_create_immed(struct wl_client *c, struct wl_resource *r, uint32_t id, int32_t w, int32_t h, uint32_t fmt, uint32_t flags) { dp_make(c, r, id, w, h, fmt, flags, 1); }
static const struct zwp_linux_buffer_params_v1_interface dp_impl = { dp_destroy, dp_add, dp_create, dp_create_immed };
static void ld_destroy(struct wl_client *c, struct wl_resource *r) { wl_resource_destroy(r); }
static void ld_create_params(struct wl_client *c, struct wl_resource *r, uint32_t id) {
    struct dparams *p = calloc(1, sizeof *p); p->fd = -1;
    struct wl_resource *pr = wl_resource_create(c, &zwp_linux_buffer_params_v1_interface, wl_resource_get_version(r), id);
    if (!pr) { free(p); wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(pr, &dp_impl, p, dp_gone);
}
static void ld_feedback(struct wl_client *c, struct wl_resource *r, uint32_t id) { wl_resource_post_error(r, 0, "feedback is not supported (use version 3)"); }
static void ld_sfeedback(struct wl_client *c, struct wl_resource *r, uint32_t id, struct wl_resource *surf) { ld_feedback(c, r, id); }
static const struct zwp_linux_dmabuf_v1_interface ld_impl = { ld_destroy, ld_create_params, ld_feedback, ld_sfeedback };
static void bind_dmabuf(struct wl_client *c, void *d, uint32_t v, uint32_t id) {
    struct wl_resource *r = wl_resource_create(c, &zwp_linux_dmabuf_v1_interface, v > 3 ? 3 : v, id);
    if (!r) { wl_client_post_no_memory(c); return; }
    wl_resource_set_implementation(r, &ld_impl, NULL, NULL);
    uint32_t fm[2] = { DRM_FORMAT_XRGB8888, DRM_FORMAT_ARGB8888 };
    for (int i = 0; i < 2; i++) {
        if (v >= 3) zwp_linux_dmabuf_v1_send_modifier(r, fm[i], 0, 0);      /* DRM_FORMAT_MOD_LINEAR */
        else zwp_linux_dmabuf_v1_send_format(r, fm[i]);
    }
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
    wl_list_init(&surfaces); wl_list_init(&pointers); wl_list_init(&keyboards);
    init_keymap();
    dpy = wl_display_create();
    const char *sock = getenv("WL_SOCKET"); if (!sock) sock = "wayland-0";
    if (wl_display_add_socket(dpy, sock)) { fprintf(stderr, "sp-wlcomp: cannot add socket %s (XDG_RUNTIME_DIR=%s)\n", sock, getenv("XDG_RUNTIME_DIR")); return 1; }
    wl_display_init_shm(dpy);
    wl_display_add_shm_format(dpy, WL_SHM_FORMAT_ARGB8888);
    wl_global_create(dpy, &wl_compositor_interface, 4, NULL, bind_compositor);
    wl_global_create(dpy, &wl_output_interface, 3, NULL, bind_output);
    wl_global_create(dpy, &wl_seat_interface, 5, NULL, bind_seat);
    wl_global_create(dpy, &xdg_wm_base_interface, 3, NULL, bind_wm);
    wl_global_create(dpy, &wl_subcompositor_interface, 1, NULL, bind_subc);
    wl_global_create(dpy, &wl_data_device_manager_interface, 3, NULL, bind_ddm);
    wl_global_create(dpy, &zwp_linux_dmabuf_v1_interface, 3, NULL, bind_dmabuf);
    ring_timer = wl_event_loop_add_timer(wl_display_get_event_loop(dpy), poll_ring, NULL); wl_event_source_timer_update(ring_timer, 10);
    redraw();
    fprintf(stderr, "sp-wlcomp: serving %s on %s, screen %s %dx%d\n", sock, getenv("XDG_RUNTIME_DIR"), sc, W, H);
    wl_display_run(dpy);
    return 0;
}
