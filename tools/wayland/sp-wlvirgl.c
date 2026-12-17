/* sp-wlvirgl: renders with the real GPU (Mesa's virtio_gpu driver, virgl: no LIBGL_ALWAYS_SOFTWARE) into a GBM surface on the render node, locks the
   front buffer, and sends it to sp-wlcomp as a zwp_linux_dmabuf_v1 buffer (PRIME export, not wl_shm): the picture a GPU context drew becomes a window on
   the SprintOS desktop through the same dmabuf path sp-wldmabuf used for a CPU-filled buffer. Pattern: left half red, right half green, a blue triangle
   (as sp-wlegl), so a screenshot shows whether the GPU's own rendering reached the screen. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <wayland-client.h>
#include <gbm.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include "xdg-shell-client-protocol.h"
#include "linux-dmabuf-unstable-v1-client-protocol.h"
#define FOURCC_XRGB8888 0x34325258

static struct wl_compositor *comp; static struct xdg_wm_base *wm; static struct zwp_linux_dmabuf_v1 *dma;
static int configured, done_frame;
static void reg_global(void *d, struct wl_registry *r, uint32_t name, const char *iface, uint32_t v) {
    if (!strcmp(iface, "wl_compositor")) comp = wl_registry_bind(r, name, &wl_compositor_interface, 4);
    else if (!strcmp(iface, "xdg_wm_base")) wm = wl_registry_bind(r, name, &xdg_wm_base_interface, 1);
    else if (!strcmp(iface, "zwp_linux_dmabuf_v1")) dma = wl_registry_bind(r, name, &zwp_linux_dmabuf_v1_interface, v > 3 ? 3 : v);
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
static GLuint shader(GLenum type, const char *src) { GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, NULL); glCompileShader(s); GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok); if (!ok) { char l[512]; glGetShaderInfoLog(s, 512, NULL, l); printf("WLVIRGL shader: %s\n", l); exit(1); } return s; }

int main(int argc, char **argv) {
    int w = argc > 1 ? atoi(argv[1]) : 200, h = argc > 2 ? atoi(argv[2]) : 120;
    const char *node = getenv("WLVIRGL_NODE"); if (!node) node = "/dev/dri/renderD128";
    int drm = open(node, O_RDWR | O_CLOEXEC);
    if (drm < 0) { perror("WLVIRGL open render node"); return 1; }
    struct gbm_device *gd = gbm_create_device(drm);
    if (!gd) { printf("WLVIRGL gbm_create_device failed\n"); return 1; }
    printf("WLVIRGL gbm backend %s\n", gbm_device_get_backend_name(gd)); fflush(stdout);
    struct gbm_surface *gs = gbm_surface_create(gd, w, h, GBM_FORMAT_XRGB8888, GBM_BO_USE_RENDERING | GBM_BO_USE_SCANOUT);
    if (!gs) { printf("WLVIRGL gbm_surface_create failed\n"); return 1; }

    EGLDisplay ed = eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, gd, NULL);
    EGLint maj, min;
    if (ed == EGL_NO_DISPLAY || !eglInitialize(ed, &maj, &min)) { printf("WLVIRGL eglInitialize failed (0x%x)\n", eglGetError()); return 1; }
    printf("WLVIRGL EGL %d.%d %s\n", maj, min, eglQueryString(ed, EGL_VENDOR)); fflush(stdout);
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ca[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
    EGLConfig cfgs[64]; EGLint n;
    if (!eglChooseConfig(ed, ca, cfgs, 64, &n) || n < 1) { printf("WLVIRGL no config (0x%x)\n", eglGetError()); return 1; }
    EGLConfig cfg = cfgs[0]; int found = 0;
    for (int i = 0; i < n; i++) {
        EGLint vid = 0;
        if (eglGetConfigAttrib(ed, cfgs[i], EGL_NATIVE_VISUAL_ID, &vid) && (uint32_t)vid == GBM_FORMAT_XRGB8888) { cfg = cfgs[i]; found = 1; break; }
    }
    printf("WLVIRGL %d configs, matching visual id %s\n", n, found ? "found" : "NOT found (using config 0)"); fflush(stdout);
    EGLint xa[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLContext ctx = eglCreateContext(ed, cfg, EGL_NO_CONTEXT, xa);
    EGLSurface es = eglCreateWindowSurface(ed, cfg, (EGLNativeWindowType)gs, NULL);
    if (ctx == EGL_NO_CONTEXT || es == EGL_NO_SURFACE) { printf("WLVIRGL context/surface failed (0x%x)\n", eglGetError()); return 1; }
    if (!eglMakeCurrent(ed, es, es, ctx)) { printf("WLVIRGL make current failed (0x%x)\n", eglGetError()); return 1; }
    printf("WLVIRGL GL %s | %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION)); fflush(stdout);

    GLuint vs = shader(GL_VERTEX_SHADER, "attribute vec2 p; void main(){ gl_Position = vec4(p, 0.0, 1.0); }");
    GLuint fs = shader(GL_FRAGMENT_SHADER, "precision mediump float; void main(){ gl_FragColor = vec4(0.0, 0.0, 1.0, 1.0); }");
    GLuint pr = glCreateProgram(); glAttachShader(pr, vs); glAttachShader(pr, fs); glBindAttribLocation(pr, 0, "p"); glLinkProgram(pr); glUseProgram(pr);
    static const GLfloat tri[] = { -0.9f, -0.9f, 0.9f, -0.9f, 0.0f, 0.9f };
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, tri); glEnableVertexAttribArray(0);
    glViewport(0, 0, w, h);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, w / 2, h); glClearColor(1, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glScissor(w / 2, 0, w - w / 2, h); glClearColor(0, 1, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glFinish();
    if (!eglSwapBuffers(ed, es)) { printf("WLVIRGL swap failed (0x%x)\n", eglGetError()); return 1; }
    printf("WLVIRGL rendered\n"); fflush(stdout);

    struct gbm_bo *bo = gbm_surface_lock_front_buffer(gs);
    if (!bo) { printf("WLVIRGL lock front buffer failed\n"); return 1; }
    int stride = gbm_bo_get_stride(bo);
    int fd = gbm_bo_get_fd(bo);
    printf("WLVIRGL front bo stride %d fd %d\n", stride, fd); fflush(stdout);
    if (fd < 0) { printf("WLVIRGL gbm_bo_get_fd failed\n"); return 1; }

    struct wl_display *dpy = wl_display_connect(NULL);
    if (!dpy) { printf("WLVIRGL connect failed\n"); return 1; }
    struct wl_registry *reg = wl_display_get_registry(dpy); wl_registry_add_listener(reg, &reg_l, NULL);
    wl_display_roundtrip(dpy); wl_display_roundtrip(dpy);
    if (!comp || !wm || !dma) { printf("WLVIRGL missing globals comp=%p wm=%p dmabuf=%p\n", (void *)comp, (void *)wm, (void *)dma); return 1; }
    xdg_wm_base_add_listener(wm, &wm_l, NULL);
    struct wl_surface *surf = wl_compositor_create_surface(comp);
    struct xdg_surface *xs = xdg_wm_base_get_xdg_surface(wm, surf); xdg_surface_add_listener(xs, &xs_l, NULL);
    struct xdg_toplevel *top = xdg_surface_get_toplevel(xs); xdg_toplevel_add_listener(top, &top_l, NULL); xdg_toplevel_set_title(top, "sp-wlvirgl");
    wl_surface_commit(surf);
    while (!configured) if (wl_display_dispatch(dpy) < 0) { printf("WLVIRGL dispatch failed\n"); return 1; }

    struct zwp_linux_buffer_params_v1 *p = zwp_linux_dmabuf_v1_create_params(dma);
    zwp_linux_buffer_params_v1_add(p, fd, 0, 0, stride, 0, 0);
    struct wl_buffer *buf = zwp_linux_buffer_params_v1_create_immed(p, w, h, FOURCC_XRGB8888, 0);
    zwp_linux_buffer_params_v1_destroy(p);
    wl_surface_attach(surf, buf, 0, 0);
    wl_surface_damage(surf, 0, 0, w, h);
    struct wl_callback *cb = wl_surface_frame(surf);
    wl_callback_add_listener(cb, &frame_l, NULL);
    wl_surface_commit(surf);
    while (!done_frame) if (wl_display_dispatch(dpy) < 0) { printf("WLVIRGL dispatch failed\n"); return 1; }
    printf("WLVIRGL PASS %dx%d\n", w, h); fflush(stdout);
    if (getenv("WLVIRGL_HOLD")) sleep(atoi(getenv("WLVIRGL_HOLD")));
    return 0;
}
