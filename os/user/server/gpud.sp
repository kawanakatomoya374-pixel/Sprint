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
    elif op == "flush":
        gpu.flush(to_int(q[1]), to_int(q[2]), to_int(q[3]), to_int(q[4]))
    elif op == "cursor_image":
        let seg = ipc.shm_open(to_int(q[1]))
        let good = gpu.set_cursor_image(seg[0], to_int(q[2]), to_int(q[3]))
        ipc.shm_close(seg[0])
        ipc.send(src, "ok" if good else "err\tEIO\tcursor image failed")
    elif op == "cursor_move":
        gpu.cursor_move(to_int(q[1]), to_int(q[2]))
log("bye")
