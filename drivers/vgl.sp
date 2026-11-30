# vgl: encoders for VirGL command buffers (the 3D command stream QEMU's virtio-gpu-gl executes with the host's OpenGL), after virgl_protocol.h of the Mesa project.
# Every function returns an array of 32-bit words to append to a command list; vgpu.Gpu.submit3d(ctx, words) sends the list. Pure computation: no hardware access.
const CMD_CREATE_OBJECT = 1
const CMD_BIND_OBJECT = 2
const CMD_SET_FRAMEBUFFER_STATE = 5
const CMD_CLEAR = 7

export const OBJ_SURFACE = 8
export const FMT_B8G8R8A8 = 1
export const FMT_B8G8R8X8 = 2
export const BIND_RENDER_TARGET = 2
export const BIND_SAMPLER_VIEW = 8
export const BIND_SCANOUT = 1 << 18
export const CLEAR_COLOR0 = 4

func header(cmd, obj, n):
    return cmd | (obj << 8) | (n << 16)

# the bits of an IEEE-754 single for a number (colours: 0.0 to 1.0)
export func fbits(x):
    if x == 0:
        return 0
    let sign = 0
    let m = x
    if m < 0:
        sign = 1 << 31
        m = 0 - m
    let e = 0
    while m >= 2:
        m = m / 2
        e += 1
    while m < 1:
        m = m * 2
        e -= 1
    let frac = to_int((m - 1) * 8388608 + 0.5)
    if frac >= 8388608:
        frac = 0
        e += 1
    return sign | ((e + 127) << 23) | frac

# a surface object on a resource, so it can be rendered to
export func create_surface(handle, res, fmt):
    return [header(CMD_CREATE_OBJECT, OBJ_SURFACE, 5), handle, res, fmt, 0, 0]

# the framebuffer: one colour buffer (a surface handle), no depth
export func set_framebuffer(cbuf):
    return [header(CMD_SET_FRAMEBUFFER_STATE, 0, 3), 1, 0, cbuf]

export func clear_color(r, g, b, a):
    return [header(CMD_CLEAR, 0, 8), CLEAR_COLOR0, fbits(r), fbits(g), fbits(b), fbits(a), 0, 0, 0]
