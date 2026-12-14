/* sp-wlplay: a video player for sp-wlcomp: decodes the first video stream of a file with FFmpeg (libavformat / libavcodec / libswscale, software),
   converts the pictures to XRGB8888 and shows them in an xdg_toplevel through wl_shm, paced by the presentation times.
   usage: sp-wlplay FILE [LOOPS]   Prints WLPLAY lines: the stream, the number of frames, the decode speed and the pixel at the centre of the first picture; WLPLAY PASS at the end. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <wayland-client.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libavutil/imgutils.h>
#include "xdg-shell-client-protocol.h"

static struct wl_compositor *comp; static struct wl_shm *shm; static struct xdg_wm_base *wm; static int configured;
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
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: sp-wlplay FILE [LOOPS]\n"); return 2; }
    int loops = argc > 2 ? atoi(argv[2]) : 1;
    AVFormatContext *fc = NULL;
    if (avformat_open_input(&fc, argv[1], NULL, NULL) < 0 || avformat_find_stream_info(fc, NULL) < 0) { printf("WLPLAY cannot open %s\n", argv[1]); return 1; }
    int vi = av_find_best_stream(fc, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    if (vi < 0) { printf("WLPLAY no video stream\n"); return 1; }
    AVStream *vs = fc->streams[vi];
    const AVCodec *codec = avcodec_find_decoder(vs->codecpar->codec_id);
    AVCodecContext *cc = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(cc, vs->codecpar);
    cc->thread_count = 1;
    if (avcodec_open2(cc, codec, NULL) < 0) { printf("WLPLAY cannot open the decoder\n"); return 1; }
    int w = cc->width, h = cc->height;
    printf("WLPLAY stream %s %dx%d\n", codec->name, w, h); fflush(stdout);

    struct wl_display *dpy = wl_display_connect(NULL);
    if (!dpy) { printf("WLPLAY connect failed\n"); return 1; }
    struct wl_registry *reg = wl_display_get_registry(dpy); wl_registry_add_listener(reg, &reg_l, NULL); wl_display_roundtrip(dpy);
    if (!comp || !shm || !wm) { printf("WLPLAY missing globals\n"); return 1; }
    xdg_wm_base_add_listener(wm, &wm_l, NULL);
    struct wl_surface *surf = wl_compositor_create_surface(comp);
    struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf); xdg_surface_add_listener(xs, &xs_l, NULL);
    struct xdg_toplevel *top = xdg_surface_get_toplevel(xs); xdg_toplevel_add_listener(top, &top_l, NULL); xdg_toplevel_set_title(top, "sp-wlplay");
    wl_surface_commit(surf);
    while (!configured) if (wl_display_dispatch(dpy) < 0) return 1;
    int stride = w * 4, size = stride * h;
    int fd = memfd_create("wlvideo", 0); if (fd < 0 || ftruncate(fd, size)) { printf("WLPLAY memfd failed\n"); return 1; }
    uint8_t *px = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
    struct wl_buffer *buf = wl_shm_pool_create_buffer(pool, 0, w, h, stride, WL_SHM_FORMAT_XRGB8888);
    wl_shm_pool_destroy(pool); close(fd);

    struct SwsContext *sws = sws_getContext(w, h, cc->pix_fmt, w, h, AV_PIX_FMT_BGRA, SWS_BILINEAR, NULL, NULL, NULL);
    AVPacket *pk = av_packet_alloc(); AVFrame *fr = av_frame_alloc();
    long frames = 0; double t_dec = 0, t0 = now(), first_pts = -1; int centre = 0;
    for (int loop = 0; loop < loops; loop++) {
        av_seek_frame(fc, vi, 0, AVSEEK_FLAG_BACKWARD); avcodec_flush_buffers(cc);
        int eof = 0;
        while (!eof) {
            int r = av_read_frame(fc, pk);
            if (r < 0) { avcodec_send_packet(cc, NULL); eof = 1; }
            else if (pk->stream_index != vi) { av_packet_unref(pk); continue; }
            else { double a = now(); avcodec_send_packet(cc, pk); t_dec += now() - a; av_packet_unref(pk); }
            for (;;) {
                double a = now(); int g = avcodec_receive_frame(cc, fr); t_dec += now() - a;
                if (g < 0) break;
                uint8_t *dst[4] = { px, 0, 0, 0 }; int dls[4] = { stride, 0, 0, 0 };
                a = now(); sws_scale(sws, (const uint8_t *const *)fr->data, fr->linesize, 0, h, dst, dls); t_dec += now() - a;
                if (frames == 0) { uint32_t c = ((uint32_t *)px)[(h / 2) * w + w / 2]; centre = (int)(c & 0xffffff); printf("WLPLAY first %06x\n", centre); fflush(stdout); }
                double pts = fr->best_effort_timestamp == AV_NOPTS_VALUE ? frames * 0.1 : fr->best_effort_timestamp * av_q2d(vs->time_base);
                if (first_pts < 0) first_pts = pts;
                wl_surface_attach(surf, buf, 0, 0); wl_surface_damage(surf, 0, 0, w, h); wl_surface_commit(surf);
                wl_display_roundtrip(dpy);
                double due = t0 + (pts - first_pts) + loop * 0, left = due - now();
                if (!getenv("WLPLAY_FAST") && left > 0) usleep((useconds_t)(left * 1e6));
                frames++;
                av_frame_unref(fr);
            }
        }
        t0 = now() - 0; first_pts = -1;
    }
    printf("WLPLAY frames %ld, decode+convert %.1f ms/frame (%.1f fps)\n", frames, t_dec * 1000 / (frames ? frames : 1), frames / (t_dec > 0 ? t_dec : 1)); fflush(stdout);
    printf("WLPLAY PASS\n"); fflush(stdout);
    if (getenv("WLPLAY_HOLD")) sleep(atoi(getenv("WLPLAY_HOLD")));
    return 0;
}
