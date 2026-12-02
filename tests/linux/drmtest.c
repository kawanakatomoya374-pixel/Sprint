/* The virtio_gpu DRM render node of the Linux layer: version, capabilities, a buffer object with mmap, a data round trip through the host, and a GPU clear submitted with EXECBUFFER.
 * Build: gcc -O2 -o drmtest drmtest.c (uses the kernel's DRM headers). Run on SprintOS with a VirGL card (QEMU virtio-vga-gl). */
#include <stdio.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <drm/virtgpu_drm.h>
#define VCMD(cmd, obj, len) ((uint32_t)(cmd) | ((uint32_t)(obj) << 8) | ((uint32_t)(len) << 16))
static int fd;
static int mkres(uint32_t w, uint32_t h, uint32_t bind, struct drm_virtgpu_resource_create *rc) {
    memset(rc, 0, sizeof *rc);
    rc->target = 2; rc->format = 2; rc->bind = bind; rc->width = w; rc->height = h; rc->depth = 1; rc->array_size = 1; rc->size = w * h * 4; rc->stride = w * 4;
    return ioctl(fd, DRM_IOCTL_VIRTGPU_RESOURCE_CREATE, rc);
}
static uint32_t *mapbo(uint32_t handle, size_t len) {
    struct drm_virtgpu_map m = { 0, handle, 0 };
    if (ioctl(fd, DRM_IOCTL_VIRTGPU_MAP, &m)) return NULL;
    void *p = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, m.offset);
    return p == MAP_FAILED ? NULL : p;
}
static int xfer(unsigned long req, uint32_t bo, uint32_t w, uint32_t h) {
    struct drm_virtgpu_3d_transfer_to_host t;
    memset(&t, 0, sizeof t);
    t.bo_handle = bo; t.box.w = w; t.box.h = h; t.box.d = 1; t.stride = w * 4;
    return ioctl(fd, req, &t);
}
int main(void) {
    fd = open("/dev/dri/renderD128", O_RDWR);
    if (fd < 0) { perror("open"); return 1; }
    char name[32] = "", date[32] = "", desc[64] = "";
    struct drm_version v; memset(&v, 0, sizeof v);
    v.name = name; v.name_len = sizeof name - 1; v.date = date; v.date_len = sizeof date - 1; v.desc = desc; v.desc_len = sizeof desc - 1;
    int vr = ioctl(fd, DRM_IOCTL_VERSION, &v);
    printf("DRM version = %d: %d.%d.%d name=%s\n", vr, v.version_major, v.version_minor, v.version_patchlevel, name);
    struct drm_get_cap gc = { DRM_CAP_PRIME, 0 };
    int cr = ioctl(fd, DRM_IOCTL_GET_CAP, &gc);
    printf("DRM cap PRIME = %d value %llu\n", cr, (unsigned long long)gc.value);
    for (uint64_t p = 1; p <= 8; ++p) {
        uint64_t val = 0xdead; struct drm_virtgpu_getparam gp = { p, (uintptr_t)&val };
        int r = ioctl(fd, DRM_IOCTL_VIRTGPU_GETPARAM, &gp);
        printf("DRM getparam %llu = %llu (ret %d)\n", (unsigned long long)p, (unsigned long long)val, r);
    }
    for (uint32_t id = 1; id <= 2; ++id) {
        uint8_t buf[2048]; memset(buf, 0, sizeof buf);
        struct drm_virtgpu_get_caps c = { id, id, (uintptr_t)buf, sizeof buf, 0 };
        int r = ioctl(fd, DRM_IOCTL_VIRTGPU_GET_CAPS, &c);
        uint32_t nz = 0; for (int i = 0; i < 2048; ++i) nz += buf[i] != 0;
        printf("DRM get_caps id=%u ret=%d nonzero_bytes=%u\n", id, r, nz);
    }
    struct drm_virtgpu_context_init ci = { 0, 0, 0 };
    printf("DRM context_init = %d\n", ioctl(fd, DRM_IOCTL_VIRTGPU_CONTEXT_INIT, &ci));
    struct drm_virtgpu_resource_create a;
    printf("DRM create A = %d\n", mkres(64, 64, 0x2 | 0x8, &a));
    printf("DRM A bo=%u res=%u size=%u\n", a.bo_handle, a.res_handle, a.size);
    uint32_t *pa = mapbo(a.bo_handle, 64 * 64 * 4);
    printf("DRM mmap A = %s\n", pa ? "ok" : "FAILED");
    if (!pa) return 1;
    for (int i = 0; i < 64 * 64; ++i) pa[i] = 0x00123456u + i;
    printf("DRM to_host = %d\n", xfer(DRM_IOCTL_VIRTGPU_TRANSFER_TO_HOST, a.bo_handle, 64, 64));
    memset(pa, 0, 64 * 64 * 4);
    printf("DRM from_host = %d\n", xfer(DRM_IOCTL_VIRTGPU_TRANSFER_FROM_HOST, a.bo_handle, 64, 64));
    int bad = 0; for (int i = 0; i < 64 * 64; ++i) bad += pa[i] != 0x00123456u + i;
    printf("DRM roundtrip mismatches = %d (pixel0=%08x pixel100=%08x)\n", bad, pa[0], pa[100]);
    uint32_t cmd[24]; int n = 0; float g[4] = { 0.f, 1.f, 0.f, 1.f };
    cmd[n++] = VCMD(1, 8, 5); cmd[n++] = 77; cmd[n++] = a.res_handle; cmd[n++] = 2; cmd[n++] = 0; cmd[n++] = 0;
    cmd[n++] = VCMD(5, 0, 3); cmd[n++] = 1; cmd[n++] = 0; cmd[n++] = 77;
    cmd[n++] = VCMD(7, 0, 8); cmd[n++] = 1u << 2; memcpy(&cmd[n], g, 16); n += 4; cmd[n++] = 0; cmd[n++] = 0; cmd[n++] = 0;
    struct drm_virtgpu_execbuffer eb; memset(&eb, 0, sizeof eb);
    eb.flags = VIRTGPU_EXECBUF_FENCE_FD_OUT; eb.size = n * 4; eb.command = (uintptr_t)cmd; eb.fence_fd = -1;
    printf("DRM execbuffer = %d fence_fd=%d\n", ioctl(fd, DRM_IOCTL_VIRTGPU_EXECBUFFER, &eb), eb.fence_fd);
    struct drm_virtgpu_3d_wait w = { a.bo_handle, 0 };
    printf("DRM wait = %d\n", ioctl(fd, DRM_IOCTL_VIRTGPU_WAIT, &w));
    printf("DRM from_host = %d\n", xfer(DRM_IOCTL_VIRTGPU_TRANSFER_FROM_HOST, a.bo_handle, 64, 64));
    int green = 0; for (int i = 0; i < 64 * 64; ++i) green += (pa[i] & 0x00FFFFFFu) == 0x0000FF00u;
    printf("DRM gpu clear: %d of 4096 pixels are green (pixel0=%08x)\n", green, pa[0]);
    struct drm_gem_close gcl = { a.bo_handle, 0 };
    printf("DRM gem_close = %d\n", ioctl(fd, DRM_IOCTL_GEM_CLOSE, &gcl));
    close(fd);
    printf("DRM done\n");
    return 0;
}
