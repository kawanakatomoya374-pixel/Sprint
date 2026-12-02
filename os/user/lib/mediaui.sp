# mediaui: the image viewer, the audio player and the video player of the desktop (guid). Pictures of JPEG / WebP / anything FFmpeg knows come from the `media` module, PNG / BMP / GIF
# from the image decoders written in Sprint (stdlib/image.sp), WAV from stdlib/wav.sp; sound goes to audiod (the AC'97 driver) as 48 kHz stereo blocks in shared memory, and the
# video player keeps its pictures in step with the sound by asking audiod how much has been played.
#
#   let ui = mediaui.install({desk: desk, log: log, place: place, disk: disk_conn})
#   ui.open_image(ic), ui.open_audio(ic), ui.open_video(ic)           window openers (the desktop's icons)
#   ui.audio_message(text)                                            what audiod answered (guid's main loop passes it on)
import gui
import gfx
import ipc
import media
import image
import psys
import typed

const AUDIO_SLOT = 65536
const AUDIO_RING = 786432            # bytes of the sound ring: decoded blocks follow each other in it, so several can go to audiod in one message
const VIDEO_SLOTS = 8
const BYTES_PER_MS = 192            # 48000 Hz * 2 channels * 2 bytes

func lower(s):
    return s.lower()

func ext_of(name):
    let i = -1
    let k = 0
    for c in name.codepoints():
        if c == 46:
            i = k
        k += 1
    return name.slice(i + 1, len(name)).lower() if i >= 0 else ""

func has_ext(name, exts):
    return exts.contains(ext_of(name))

func imin(a, b):
    return a if a < b else b

func fit(w, h, mw, mh):
    let sc = 1.0
    if w > mw:
        sc = mw / w
    if h * sc > mh:
        sc = mh / h
    return [imax_(2, to_int(w * sc)), imax_(2, to_int(h * sc))]

func imax_(a, b):
    return a if a > b else b

# a canvas holding w x h pixels that are B, G, R, 0 in a typed.u8 (what swscale writes) or already in a shared segment at `va`
func canvas_from_bgr0(buf, w, h):
    let c = gfx.canvas(w, h, 0)
    let seg = ipc.shm_create(w * h * 4)
    ipc.shm_put(seg[1], 0, buf)
    ipc.shm_to_canvas(seg[1], c)
    ipc.shm_close(seg[1])
    return c

export func install(ctx):
    let desk = ctx.desk
    let log = ctx.log
    let ui = {}

    # ---- a list of the files of the disk (folders to walk into, files of the kinds the window wants) ----
    func browser(exts, on_file, rows):
        let st = {cwd: "/"}
        let list = gui.listbox([], nil, rows)
        let where = gui.label("/")
        func refresh():
            let items = []
            if st.cwd != "/":
                items.append("..")
            let names = []
            try:
                for e in ctx.disk().listdir(st.cwd):
                    if e.kind == "d" or e.kind == "dir":
                        names.append("/" .. e.name)
                    elif has_ext(e.name, exts):
                        names.append(e.name)
            catch e:
                log("media: cannot list " .. st.cwd .. ": " .. e.message)
            names.sort((x, y) => x < y)
            for n in names:
                items.append(n.slice(1, len(n)) .. "/" if n.starts_with("/") else n)
            list.items = items
            list.selected = -1
            list.top = 0
            list.dirty()
            where.set_text(st.cwd)
        func pick(l):
            if l.selected < 0:
                return nil
            let name = l.items[l.selected]
            if name == "..":
                let parts = st.cwd.split("/")
                parts.remove_at(len(parts) - 1)
                st.cwd = parts.join("/")
                if st.cwd == "":
                    st.cwd = "/"
                refresh()
            elif name.ends_with("/"):
                st.cwd = (st.cwd if st.cwd == "/" else st.cwd .. "/") .. name.slice(0, len(name) - 1)
                refresh()
            else:
                on_file((st.cwd if st.cwd == "/" else st.cwd .. "/") .. name)
        list.on_select = pick
        refresh()
        return {list: list, where: where, refresh: refresh}

    # ---- the image viewer ----
    func open_image(ic = nil):
        let p = ctx.place()
        const FW = 360
        const FH = 300
        let view = gui.ImageView(gfx.canvas(FW, FH, 0x202020), 1)
        let info = gui.label("Pick a picture (JPEG, PNG, WebP, GIF, BMP ...)", 1, 0)
        let st = {frames: nil, idx: 0, due: 0}
        func show_path(path):
            let t0 = psys.ms()
            let data = ctx.disk().read_bytes(path)
            let ext = ext_of(path)
            let frames = []
            let w = 0
            let h = 0
            try:
                if ext == "png" or ext == "bmp" or ext == "gif":
                    let im = image.decode(data)
                    w = im.width
                    h = im.height
                    let box = fit(w, h, FW, FH)
                    let src_frames = im.frames if "frames" in im else [{rgba: im.rgba, delay_ms: 0}]
                    for f in src_frames:
                        let out = typed.u8(box[0] * box[1] * 4)
                        media.scale(f.rgba, w, h, out, box[0], box[1])
                        frames.append({canvas: canvas_from_bgr0(out, box[0], box[1]), delay_ms: f.delay_ms})
                else:
                    let m = media.open(data, FW, FH)
                    let mi = media.info(m)
                    w = mi[1]
                    h = mi[2]
                    let seg = ipc.shm_create(mi[7] * mi[8] * 4)
                    let got = false
                    let tries = 0
                    while not got and tries < 200:
                        let r = media.next(m, seg[1], seg[1])
                        tries += 1
                        if r[0] == 1:
                            let c = gfx.canvas(mi[7], mi[8], 0)
                            ipc.shm_to_canvas(seg[1], c)
                            frames.append({canvas: c, delay_ms: 0})
                            got = true
                        elif r[0] == 0:
                            break
                    ipc.shm_close(seg[1])
                    media.close(m)
            catch e:
                info.set_text("Cannot show " .. path .. ": " .. e.message)
                log("media: cannot show " .. path .. ": " .. e.message)
                return nil
            if len(frames) == 0:
                info.set_text("Nothing to show in " .. path)
                return nil
            st.frames = frames
            st.idx = 0
            st.due = psys.ms() + frames[0].delay_ms
            view.set_image(frames[0].canvas)
            view.dirty()
            info.set_text(path .. "  " .. to_string(w) .. "x" .. to_string(h) .. ("  " .. to_string(len(frames)) .. " frames" if len(frames) > 1 else "") .. "  " .. to_string(psys.ms() - t0) .. " ms")
            log("media: image " .. path .. " " .. to_string(w) .. "x" .. to_string(h))
        func tick(a):
            if st.frames != nil and len(st.frames) > 1 and view.app != nil and psys.ms() >= st.due:
                st.idx = (st.idx + 1) % len(st.frames)
                let f = st.frames[st.idx]
                view.set_image(f.canvas)
                view.dirty()
                st.due = psys.ms() + (f.delay_ms if f.delay_ms > 0 else 100)
        desk.every(20, tick)
        let b = browser(["png", "jpg", "jpeg", "bmp", "gif", "webp", "tif", "tiff", "ico"], show_path, 14)
        let left = gui.column([b.where, b.list], 4, 4)
        desk.open_window("Image viewer", p[0], p[1], 600, 360, gui.row([left, gui.column([view, info], 4, 4)], 4, 6))
        log("open Image viewer")
        let first = ctx.autoopen()
        if first != "":
            show_path(first)

    # ---- the player (audio and video) ----
    let audio_pid = nil
    let players = []              # the open players, to hand audiod's answers to
    func audio_server():
        if audio_pid == nil:
            audio_pid = ipc.lookup("audio")
        return audio_pid
    func audio_message(text):
        let q = text.split("\t")
        for pl in players:
            if q[0] == "ok" and len(q) == 1:
                pl.acked = true                                   # a block of sound is queued for the DMA
            elif q[0] == "ok" and len(q) == 2:
                pl.played = to_int(q[1])                          # the answer to "pos"
                pl.pos_known = true
    ui.audio_message = audio_message

    func open_player(title, video):
        let p = ctx.place()
        const VW = 400
        const VH = 225
        let pl = {h: nil, playing: false, acked: true, played: 0, pos_known: false, base_pts: -1, sent: 0, aq: [], vq: [], vseg: nil, aseg: nil, info: nil, canvas: nil,
                  eof: false, t0: 0, path: "", last_pos_q: 0, ended: false, shown_pts: 0, duration: 0, vslot_next: 0, aoff: 0, primed: false}
        let status = gui.label("Pick a file", 1, 0)
        let bar = gui.progress(0, 1000)
        let view = gui.ImageView(gfx.canvas(VW, VH, 0x000000), 1) if video else nil
        func stop():
            if pl.h != nil:
                media.close(pl.h)
                pl.h = nil
            if pl.vseg != nil:
                ipc.shm_close(pl.vseg[1])
                pl.vseg = nil
            if pl.aseg != nil:
                ipc.shm_close(pl.aseg[1])
                pl.aseg = nil
            pl.playing = false
        func start(path):
            stop()
            let srv = audio_server()
            try:
                let data = ctx.disk().read_bytes(path)
                pl.h = media.open(data, VW, VH)
            catch e:
                status.set_text("Cannot play " .. path .. ": " .. e.message)
                return nil
            pl.info = media.info(pl.h)
            pl.path = path
            pl.duration = pl.info[0]
            pl.aq = []
            pl.vq = []
            pl.acked = true
            pl.played = 0
            pl.pos_known = false
            pl.base_pts = -1
            pl.sent = 0
            pl.eof = false
            pl.ended = false
            pl.primed = false
            pl.shown_pts = 0
            if pl.info[4] == 1 and srv != nil:
                pl.aseg = ipc.shm_create(AUDIO_RING)
                pl.aoff = 0
            if pl.info[9] == 1:
                pl.vseg = ipc.shm_create(pl.info[7] * pl.info[8] * 4 * VIDEO_SLOTS)
                if video:
                    pl.canvas = gfx.canvas(pl.info[7], pl.info[8], 0)
            pl.t0 = psys.ms()
            pl.playing = true
            status.set_text(path .. "  " .. media.names(pl.h) .. (" (no sound server)" if pl.info[4] == 1 and srv == nil else ""))
            log("media: playing " .. path .. " " .. media.names(pl.h))
        # where the playback is, in ms of the file: the wall clock, started again when the first block of sound goes to the card (so pictures and sound begin together)
        func clock():
            return psys.ms() - pl.t0
        func decode(budget_ms):
            let t_end = psys.ms() + budget_ms
            while psys.ms() < t_end and not pl.eof:
                if len(pl.aq) >= 40 or len(pl.vq) >= VIDEO_SLOTS - 1:
                    break
                let vaddr = 0
                if pl.vseg != nil:
                    vaddr = pl.vseg[1] + pl.info[7] * pl.info[8] * 4 * pl.vslot_next
                let aaddr = 0
                if pl.aseg != nil:
                    aaddr = pl.aseg[1] + pl.aoff
                let r = media.next(pl.h, vaddr, aaddr)
                if r[0] == 0:
                    pl.eof = true
                elif r[0] == 1:
                    if pl.vseg != nil:
                        pl.vq.append({slot: pl.vslot_next, pts: r[1]})
                        pl.vslot_next = (pl.vslot_next + 1) % VIDEO_SLOTS
                elif r[0] == 2:
                    if pl.aseg != nil:
                        if pl.base_pts < 0:
                            pl.base_pts = r[1]
                        pl.aq.append({off: pl.aoff, bytes: r[2]})
                        pl.aoff += r[2]
                        if pl.aoff + AUDIO_SLOT > AUDIO_RING:
                            pl.aoff = 0
        func tick(a):
            if not pl.playing or pl.h == nil:
                return nil
            let srv = audio_server()
            decode(16)
            # sound: one block at a time to audiod, the next when it has queued the last
            if not pl.primed and pl.aseg != nil:                  # the first blocks wait until about 0.3 s of sound is decoded, so the card does not run dry at the start
                let have = 0
                for blk0 in pl.aq:
                    have += blk0.bytes
                if have >= 57600 or pl.eof or len(pl.vq) >= VIDEO_SLOTS - 2:
                    pl.primed = true                              # (enough sound, or the pictures are waiting and no more sound is coming soon)
            if srv != nil and pl.aseg != nil and pl.acked and pl.primed and len(pl.aq) > 0:
                let blk = pl.aq[0]
                pl.aq.remove_at(0)
                let total = blk.bytes
                while len(pl.aq) > 0 and pl.aq[0].off == blk.off + total:        # blocks that follow each other in the ring go in one message
                    total += pl.aq[0].bytes
                    pl.aq.remove_at(0)
                if pl.sent == 0 and pl.base_pts >= 0:
                    pl.t0 = psys.ms() - pl.base_pts
                ipc.send(srv, "pcm\t" .. to_string(pl.aseg[0]) .. "\t" .. to_string(blk.off) .. "\t" .. to_string(total))
                pl.acked = false
                pl.sent += total
            let now = clock()
            if pl.aseg == nil or pl.sent > 0 or pl.eof:
                while len(pl.vq) > 0 and pl.vq[0].pts <= now:
                    let f = pl.vq[0]
                    pl.vq.remove_at(0)
                    if len(pl.vq) > 0 and pl.vq[0].pts <= now:
                        continue                                  # late: skip to the newer picture
                    if view != nil and pl.canvas != nil:
                        ipc.shm_to_canvas(pl.vseg[1], pl.canvas, f.slot * pl.info[7] * pl.info[8] * 4)
                        view.set_image(pl.canvas)
                        view.dirty()
                    pl.shown_pts = f.pts
            if pl.duration > 0:
                bar.set_value(imin(1000, now * 1000 // pl.duration))
            if pl.eof and len(pl.aq) == 0 and len(pl.vq) == 0 and pl.acked:
                if not pl.ended:
                    pl.ended = true
                    status.set_text(pl.path .. "  (finished)")
                    log("media: finished " .. pl.path)
                pl.playing = false
        desk.every(10, tick)
        func toggle(w):
            if pl.h != nil:
                pl.playing = not pl.playing
        func rewind(w):
            if pl.h != nil:
                media.seek(pl.h, 0)
                pl.aq = []
                pl.vq = []
                pl.eof = false
                pl.base_pts = -1
                pl.sent = 0
                pl.played = 0
                pl.pos_known = false
                pl.t0 = psys.ms()
                pl.playing = true
        let kinds = ["mp4", "mkv", "webm", "avi", "mov", "m4v", "flv", "mpg", "mpeg", "ts", "wmv", "ogv", "gif"] if video else ["mp3", "wav", "ogg", "oga", "opus", "flac", "m4a", "aac", "wma", "aiff", "mp2", "ac3"]
        let b = browser(kinds, start, 12)
        players.append(pl)
        let controls = gui.row([gui.button("Play / Pause", toggle), gui.button("Restart", rewind), gui.button("Stop", w => stop())], 4, 2)
        let kids = []
        if video:
            kids.append(view)
        kids.append(bar)
        kids.append(controls)
        kids.append(status)
        let left = gui.column([b.where, b.list], 4, 4)
        desk.open_window(title, p[0], p[1], 660 if video else 420, 330 if video else 300, gui.row([left, gui.column(kids, 4, 4)], 4, 6))
        log("open " .. title)
        let first = ctx.autoopen()
        if first != "":
            start(first)

    func open_audio(ic = nil):
        open_player("Audio player", false)
    func open_video(ic = nil):
        open_player("Video player", true)
    ui.open_image = open_image
    ui.open_audio = open_audio
    ui.open_video = open_video
    return ui
