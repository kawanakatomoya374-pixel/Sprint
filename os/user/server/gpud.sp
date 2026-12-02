# gpud: the GPU driver server. A user process (not part of the kernel) that drives a VirtIO-GPU (QEMU's virtio-vga / virtio-gpu-pci, 2D mode) with the
# registers and DMA memory the kernel lets it have, and serves other processes over messages as "gpu". It follows the 2D path of C-OS's virtio_gpu.c: a
# resource backed by guest memory, SET_SCANOUT, TRANSFER_TO_HOST_2D + RESOURCE_FLUSH to show a rectangle, and the cursor queue for a hardware pointer.
#
# Protocol (tab separated; "ok..." / "err<TAB>KIND<TAB>message" replies):
#   info                          -> ok<TAB>width<TAB>height<TAB>pitch<TAB>segment   the screen's pixel memory (0xXXRRGGBB words) as a shared segment
#   flush<TAB>x<TAB>y<TAB>w<TAB>h    (no reply) copy the rectangle to the host and show it
#   cursor_image<TAB>segment<TAB>hot_x<TAB>hot_y   a 24x24 canvas (0xFF00FF = transparent) shared by the client becomes the pointer image
#   cursor_move<TAB>x<TAB>y          (no reply)
#   quit
# The driver itself is drivers/vgpu.sp (it needs only uio); this file is the message loop around it.
import io
import ipc
import uio
import vgpu
import vgl

func caps_text(cs):
    let out = []
    for c in cs:
        out.append(to_string(c[0]) .. "v" .. to_string(c[1]))
    return out.join(",")

func log(s):
    print("[gpud] " .. s)
    io.flush()

let gpu = vgpu.Gpu()
let problem = gpu.open()
if problem != nil:
    log("no GPU: " .. problem)
else:
    log("VirtIO-GPU ready: " .. to_string(gpu.w) .. "x" .. to_string(gpu.h) .. ", control queue " .. to_string(gpu.ctrl.size) .. ", cursor queue " .. ("yes" if gpu.curq != nil else "no") .. ", 3D " .. ("VirGL, capsets " .. caps_text(gpu.capsets) if gpu.virgl else "no"))
if problem == nil and gpu.virgl:
    # with 3D the desktop goes through the GPU as well: its pixels are a texture, a shader draws them into the scanout surface
    let ok3 = gpu.setup3d()
    log("the desktop is shown through the GPU (VirGL textured quad): " .. ("on" if ok3 else "off, 2D"))
ipc.register("gpu")
let running = true
while running:
    io.flush()
    let m = ipc.recv_from()
    let src = m[0]
    let q = m[1].split("\t")
    let op = q[0]
    if op == "quit":
        ipc.send(src, "ok")
        running = false
    elif problem != nil:
        if op == "info":
            ipc.send(src, "err\tENODEV\t" .. problem)
    elif op == "info":
        ipc.send(src, "ok\t" .. to_string(gpu.w) .. "\t" .. to_string(gpu.h) .. "\t" .. to_string(gpu.w * 4) .. "\t" .. to_string(gpu.blk[0]))
    elif op == "clear3d":
        # a test of the 3D path: a rendering context, a render-target resource shown on the scanout, cleared to the colour (r g b in 0..255)
        if not gpu.virgl:
            ipc.send(src, "err\tENOSYS\tno VirGL")
        else:
            let ok = gpu.ctx_create(1, "sprint")
            ok = ok and gpu.res3d(3, 2, vgl.FMT_B8G8R8X8, vgl.BIND_RENDER_TARGET | vgl.BIND_SCANOUT, gpu.w, gpu.h)
            ok = ok and gpu.ctx_attach(1, 3)
            let back = gpu.backing(3, gpu.w * gpu.h * 4)
            let words = vgl.create_surface(4, 3, vgl.FMT_B8G8R8X8)
            for w in vgl.set_framebuffer(4):
                words.append(w)
            for w in vgl.clear_color(to_int(q[1]) / 255.0, to_int(q[2]) / 255.0, to_int(q[3]) / 255.0, 1.0):
                words.append(w)
            ok = ok and gpu.submit3d(1, words)
            ok = ok and gpu.scanout_res(3, gpu.w, gpu.h)
            if ok and back != nil:
                let rb = gpu.read3d(1, 3, gpu.w, gpu.h)
                log("clear3d readback " .. ("ok" if rb else "failed") .. ": pixel " .. to_string(gpu.pixel(back, 10, 10)))
            log("clear3d " .. ("done" if ok else "failed"))
            ipc.send(src, "ok" if ok else "err\tEIO\t3D command failed")
    elif op == "quad3d":
        # a test of textured drawing: a 64 x 64 checkerboard texture is drawn as a quad over the screen through a vertex and a fragment shader (TGSI text)
        if not gpu.virgl:
            ipc.send(src, "err\tENOSYS\tno VirGL")
        else:
            let W = gpu.w
            let H = gpu.h
            let ok = gpu.ctx_create(2, "sprint")
            ok = ok and gpu.res3d(13, vgl.TARGET_2D, vgl.FMT_B8G8R8X8, vgl.BIND_RENDER_TARGET | vgl.BIND_SCANOUT | vgl.BIND_SAMPLER_VIEW, W, H, 1)
            ok = ok and gpu.res3d(15, vgl.TARGET_2D, vgl.FMT_B8G8R8X8, vgl.BIND_SAMPLER_VIEW, 64, 64, 1)
            ok = ok and gpu.res3d(16, vgl.TARGET_BUFFER, vgl.FMT_R8_UNORM, vgl.BIND_VERTEX_BUFFER, 128, 1)
            for r in [13, 15, 16]:
                ok = ok and gpu.ctx_attach(2, r)
            let back = gpu.backing(13, W * H * 4)
            let tex = gpu.backing(15, 64 * 64 * 4)
            let vbo = gpu.backing(16, 128)
            for y in range(64):
                for x in range(64):
                    uio.poke32(tex[1] + 4 * (y * 64 + x), 0xFF0000 if ((x // 8) + (y // 8)) % 2 == 0 else 0x00FF00)
            # four vertices of a strip: position (x, y, z, w) in clip space, then the texture coordinate; the quad covers the middle of the screen
            let verts = [-0.5, 0.5, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 0.5, 0.5, 0.0, 1.0, 1.0, 0.0, 0.0, 0.0, -0.5, -0.5, 0.0, 1.0, 0.0, 1.0, 0.0, 0.0, 0.5, -0.5, 0.0, 1.0, 1.0, 1.0, 0.0, 0.0]
            for i in range(len(verts)):
                uio.poke32(vbo[1] + 4 * i, vgl.fbits(verts[i]))
            ok = ok and gpu.write3d(2, 15, 64, 64, 64 * 4)
            ok = ok and gpu.write3d(2, 16, 128, 1, 128)
            let words = vgl.create_surface(4, 13, vgl.FMT_B8G8R8X8)
            let seq = [vgl.set_framebuffer(4), vgl.clear_color(0.0, 0.0, 0.3, 1.0), vgl.create_blend(10, false), vgl.bind_object(vgl.OBJ_BLEND, 10), vgl.create_dsa(11), vgl.bind_object(vgl.OBJ_DSA, 11),
                       vgl.create_rasterizer(12), vgl.bind_object(vgl.OBJ_RASTERIZER, 12), vgl.create_shader(13, vgl.SHADER_VERTEX, vgl.VS_QUAD), vgl.bind_shader(13, vgl.SHADER_VERTEX),
                       vgl.create_shader(14, vgl.SHADER_FRAGMENT, vgl.FS_QUAD), vgl.bind_shader(14, vgl.SHADER_FRAGMENT),
                       vgl.create_vertex_elements(15, [[0, 0, vgl.FMT_R32G32B32A32_FLOAT], [16, 0, vgl.FMT_R32G32B32A32_FLOAT]]), vgl.bind_object(vgl.OBJ_VERTEX_ELEMENTS, 15),
                       vgl.set_vertex_buffer(32, 0, 16), vgl.set_viewport(W, H), vgl.create_sampler_view(16, 15, vgl.FMT_B8G8R8X8), vgl.create_sampler_state(17, 0),
                       vgl.set_sampler_view(vgl.SHADER_FRAGMENT, 0, 16), vgl.bind_sampler_state(vgl.SHADER_FRAGMENT, 0, 17), vgl.draw(vgl.PRIM_TRIANGLE_STRIP, 0, 4)]
            for part in seq:
                for w in part:
                    words.append(w)
            ok = ok and gpu.submit3d(2, words)
            ok = ok and gpu.scanout_res(13, W, H)
            if ok and back != nil:
                let rb = gpu.read3d(2, 13, W, H)
                log("quad3d readback " .. ("ok" if rb else "failed") .. ": corner " .. to_string(gpu.pixel(back, 5, 5)) .. " centre-left " .. to_string(gpu.pixel(back, W // 2 - W // 4 + 4, H // 2 - H // 4 + 4)) .. " centre-right " .. to_string(gpu.pixel(back, W // 2 - W // 4 + 12 * W // 128 * 2, H // 2 - H // 4 + 4)))
            log("quad3d " .. ("done" if ok else "failed"))
            ipc.send(src, "ok" if ok else "err\tEIO\t3D command failed")
    elif op == "flush":
        if gpu.on3d:
            gpu.flush3d(to_int(q[1]), to_int(q[2]), to_int(q[3]), to_int(q[4]))
        else:
            gpu.flush(to_int(q[1]), to_int(q[2]), to_int(q[3]), to_int(q[4]))
    elif op == "verify3d":
        let v = gpu.verify3d()
        log("verify3d: " .. to_string(v[0]) .. " of " .. to_string(v[1]) .. " sampled pixels of the GPU's picture equal the desktop's")
        ipc.send(src, "ok\t" .. to_string(v[0]) .. "\t" .. to_string(v[1]))
    elif op == "cursor_image":
        let seg = ipc.shm_open(to_int(q[1]))
        let good = gpu.set_cursor_image(seg[0], to_int(q[2]), to_int(q[3]))
        ipc.shm_close(seg[0])
        ipc.send(src, "ok" if good else "err\tEIO\tcursor image failed")
    elif op == "cursor_move":
        gpu.cursor_move(to_int(q[1]), to_int(q[2]))
log("bye")
