# ---- love.video and Video: Theora is decoded by _snd (snd_theora.inc) ------------------------------------------------------------------------

# where a video is: its own clock, or a Source
class DeltaSync:
    let on = false
    let at = 0.0
    let since = 0.0
    func tell(self):
        return self.at + (now() - self.since) if self.on else self.at
    func play(self):
        if not self.on:
            self.since = now()
            self.on = true
    func pause(self):
        self.at = self.tell()
        self.on = false
    func seek(self, t):
        self.at = t * 1.0
        self.since = now()
    func isPlaying(self):
        return self.on

export class VideoStream extends Base:
    let h = nil
    let name = ""
    let w = 0
    let h_ = 0
    let count = 0
    let step = 0.04             # seconds of a frame
    let sync = nil
    let front = -1              # the frame to be seen; -1: none was yet
    func init(self, h, name):
        self.h = h
        self.name = name
        let f = h.info()
        self.w = f[0]
        self.h_ = f[1]
        self.count = f[2]
        self.step = f[4] / (f[3] * 1.0)
        self.sync = DeltaSync()
    override func kinds(self):
        return ["VideoStream", "Stream", "Object"]
    func ended(self):
        return self.count < 2 or self.sync.tell() >= self.count * self.step
    # LÖVE shows a frame from the moment it ends, and never the last one
    func swap(self):
        if self.sync.isPlaying() and not self.ended():
            self.front = clamped(to_int(mth.floor(self.sync.tell() / self.step + 0.000001)) - 1, 0, self.count - 2)
    func setSync(self, s = nil):
        if is_instance(s, Source):
            self.sync = s
        elif is_instance(s, VideoStream):
            self.sync = s.sync
        elif s == nil:
            let d = DeltaSync()
            d.seek(self.sync.tell())
            if self.sync.isPlaying():
                d.play()
            self.sync = d
        else:
            fail(f"bad argument #1 to 'setSync' (Source or VideoStream or nil expected, got {got(s)})")
    func getFilename(self):
        return self.name
    func play(self):
        self.sync.play()
    func pause(self):
        self.sync.pause()
    func seek(self, t = nil):
        need_number(t, 1, "seek")
        self.move(t)
    func move(self, t):
        if is_instance(self.sync, Source):
            snd_sync()
            self.sync.h.seek(t, false)
        else:
            self.sync.seek(t)
    func rewind(self):
        self.move(0)
    func tell(self):
        return self.sync.tell()
    func isPlaying(self):
        return self.sync.isPlaying() and not self.ended()

const PLANES = ["love_VideoYChannel", "love_VideoCbChannel", "love_VideoCrChannel"]
export class Video extends Base:
    let stream = nil
    let source = nil
    let tex = nil
    let planes = nil
    let shown = -2
    let smooth = true
    func init(self, stream, scale):
        self.stream = stream
        self.tex = Texture(gfx.canvas(stream.w, stream.h_), "Image", "2d", "rgba8", scale)
        _gl.fill(self.tex.px, 0, 0, "r8", typed.u8(stream.w * stream.h_))         # black till it plays
    override func kinds(self):
        return ["Video", "Drawable", "Object"]
    func getStream(self):
        return self.stream
    func getSource(self):
        return self.source
    func setSource(self, s = nil):
        if s != nil and not is_instance(s, Source):
            fail(f"bad argument #1 to '_setSource' (Source expected, got {got(s)})")
        self.source = s
        self.stream.setSync(s)
    func play(self):
        self.stream.play()
    func pause(self):
        self.stream.pause()
    func seek(self, t = nil):
        self.stream.seek(t)
    func rewind(self):
        self.stream.rewind()
    func tell(self):
        return self.stream.tell()
    func isPlaying(self):
        return self.stream.isPlaying()
    func getWidth(self):
        return self.tex.w
    func getHeight(self):
        return self.tex.h
    func getDimensions(self):
        return [self.tex.w, self.tex.h]
    func getPixelWidth(self):
        return self.stream.w
    func getPixelHeight(self):
        return self.stream.h_
    func getPixelDimensions(self):
        return [self.stream.w, self.stream.h_]
    func setFilter(self, min = nil, mag = nil, aniso = 1.0):
        self.tex.setFilter(need_name(min, 1, "setFilter"), mag, aniso)
        self.shown = -2
        self.planes = nil
    func getFilter(self):
        return self.tex.getFilter()
    func paint(self, target):
        let s = self.stream
        s.swap()
        let own = shader != nil and shader.hasUniform(PLANES[0])
        if own:
            self.give_planes()
        elif s.front != self.shown and s.front >= 0:
            s.h.frame(s.front, self.tex.px, self.tex.mag != "nearest")
            self.shown = s.front
        g_draw(self.tex)
    # for a shader that reads the planes itself
    func give_planes(self):
        let s = self.stream
        let half = s.h.plane(max2(s.front, 0), 1)
        let cw = s.w if len(half) >= s.w * s.h_ else s.w // 2
        for i in range(3):
            if shader.hasUniform(PLANES[i]):
                let w = s.w if i == 0 else cw
                let b = s.h.plane(max2(s.front, 0), i)
                let t = Texture(_gl.tex(0, "r8", w, len(b) // w, 1, 1), "Image", "2d", "r8")
                _gl.fill(t.px, 0, 0, "r8", b)
                t.setFilter(self.tex.min, self.tex.mag)
                shader.send(PLANES[i], t)
    override func release(self):
        if self.source != nil:
            self.source.stop()
        return super.release()

func v_newVideoStream(what = nil):
    if not is_instance(what, File) and type(what) not in ["string", "int", "float"]:
        fail(f"bad argument #1 to 'newVideoStream' (File expected, got {got(what)})")
    let name = what.name if is_instance(what, File) else need_name(what, 1, "newVideoStream")
    if not files.has(name):
        fail("Could not open file " .. name .. ". Does not exist.")
    let h = _snd.video(_ldata.bytes(files.bytes(name)))
    if h == nil:
        fail("Invalid video file, video is not theora")
    return VideoStream(h, name)
export const video = {newVideoStream: v_newVideoStream}

func g_newVideo(what = nil, settings = nil):
    if settings != nil and type(settings) != "table":
        fail("bad argument #2 to newVideo (expected table)")
    let s = what if is_instance(what, VideoStream) else v_newVideoStream(what)
    let v = Video(s, (option(settings, "dpiscale", 1.0)) * 1.0)
    let sound = option(settings, "audio")
    let src = nil
    if sound != false:
        try:
            src = a_newSource(s.name, "stream")
        catch e:
            if sound == true:
                fail("Video had no audio track")
    if src != nil:
        v.setSource(src)
    else:
        s.setSync()
    return v
