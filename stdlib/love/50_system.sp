# ---- love.image, love.filesystem, love.timer, love.audio, ... ----------------
func i_newImageData(a, h = nil, format = nil, data = nil):
    if type(a) != "int" and type(a) != "float":
        let d = image_data(a)
        if is_instance(d, CompressedImageData):
            fail("Could not decode data to ImageData: unsupported encoded format")
        return d
    let w = to_int(a)
    h = to_int(h)
    if w <= 0 or h <= 0:
        fail("Invalid image size.")
    format ??= "rgba8"
    if format not in COLOR_FORMATS and format not in DEPTH_FORMATS:
        fail(f"Invalid pixel format: {format}")
    if format not in DATA_FORMATS:
        fail("ImageData does not support the " .. format .. " pixel format.")
    let d = ImageData(pixel_store(format, w, h), format)
    if data != nil:
        let b = _ldata.bytes(data if type(data) == "string" else data.bytes_())
        if len(b) != d.getSize():
            fail("The size of the raw byte string must match the ImageData's actual size in bytes.")
        _gl.fill(d.px, 0, 0, format, b)
    return d
func i_isCompressed(f):
    return is_compressed_file(files.bytes(f) if type(f) == "string" else files.bytes(f.getFilename()) if is_instance(f, File) else _ldata.bytes(f.bytes_()))
func i_newCompressedData(f):
    return CompressedImageData(files.bytes(f) if type(f) == "string" else files.bytes(f.getFilename()) if is_instance(f, File) else _ldata.bytes(f.bytes_()))
export const image = {newImageData: i_newImageData, isCompressed: i_isCompressed, newCompressedData: i_newCompressedData, newCubeFaces: cube_faces}

func now():
    return time.monotonic() - started if real else clock
func t_sleep(s):
    if real:
        time.sleep(s)
func t_step():
    let t = now()
    delta = t - clock if real else delta
    clock = t
    fps_frames += 1
    if clock - fps_from >= 1.0:
        fps = to_int(fps_frames / (clock - fps_from) + 0.5)
        fps_from = clock
        fps_frames = 0
    return delta
export const timer = {getTime: now, getDelta: () => delta, getFPS: () => fps, getAverageDelta: () => 1.0 / fps if fps > 0 else delta, sleep: t_sleep, step: t_step}

# sounds: everything a program can ask is answered as if they played, but nothing is heard
export class Source:
    let length = nil
    let state = "stopped"
    let began = 0.0
    let offset = 0.0
    let loop = false
    let vol = 1.0
    let pitch = 1.0
    let pos = [0.0, 0.0, 0.0]
    let mode = "static"
    func init(self, length, mode):
        self.length = length
        self.mode = mode
        self.pos = [0.0, 0.0, 0.0]
    func position(self):
        let t = self.offset + ((now() - self.began) * self.pitch if self.state == "playing" else 0.0)
        if self.length != nil and t >= self.length:
            if self.loop and self.length > 0:
                t = t - mth.floor(t / self.length) * self.length
            elif not self.loop:
                self.state = "stopped"
                self.offset = 0.0
                t = 0.0
        return t
    func play(self):
        if self.state != "playing":
            self.began = now()
            self.state = "playing"
            if self not in playing:
                playing.append(self)
        return true
    func pause(self):
        self.offset = self.position()
        if self.state == "playing":
            self.state = "paused"
    func stop(self):
        self.state = "stopped"
        self.offset = 0.0
    func isPlaying(self):
        self.position()
        return self.state == "playing"
    func isPaused(self):
        return self.state == "paused"
    func isStopped(self):
        self.position()
        return self.state == "stopped"
    func seek(self, t, u = nil):
        self.offset = numf(t)
        self.began = now()
    func tell(self, u = nil):
        return self.position()
    func getDuration(self, u = nil):
        return self.length ?? -1
    func setLooping(self, on):
        self.loop = on
    func isLooping(self):
        return self.loop
    func setVolume(self, v):
        self.vol = v
    func getVolume(self):
        return self.vol
    func setPitch(self, p):
        self.offset = self.position()
        self.began = now()
        self.pitch = p
    func getPitch(self):
        return self.pitch
    func setPosition(self, x, y = 0, z = 0):
        self.pos = [x, y, z]
    func getPosition(self):
        return self.pos
    func setVolumeLimits(self, a, b):
        return nil
    func setRelative(self, on):
        return nil
    func setAttenuationDistances(self, a, b):
        return nil
    func getChannelCount(self):
        return 2
    func getType(self):
        return self.mode
    func clone(self):
        let s = Source(self.length, self.mode)
        s.loop = self.loop
        s.vol = self.vol
        s.pitch = self.pitch
        return s
    func type(self):
        return "Source"
    func typeOf(self, n):
        return n in ["Source", "Object"]
    func release(self):
        self.stop()
        return true

export class SoundData extends Base:
    let data = nil        # allocated when a sample is asked for
    let rate = 44100
    let bits = 16
    let channels = 2
    let frames = 0
    func init(self, frames, rate, bits, channels):
        if type(frames) != "int" and type(frames) != "float":      # a file, FileData or Decoder: its length is known, its samples are silence
            let i = sound_info(frames)
            frames = i[0]
            rate = i[1]
            channels = i[2]
        self.frames = to_int(frames)
        self.rate = rate
        self.bits = bits
        self.channels = channels
    func setSample(self, i, a, b = nil):
        self.data ??= typed.f32(self.frames * self.channels)
        if b != nil:
            self.data[i * self.channels + a - 1] = b
        else:
            self.data[i] = a
    func getSample(self, i, c = nil):
        if self.data == nil:
            return 0.0
        return self.data[i] if c == nil else self.data[i * self.channels + c - 1]
    func getSampleCount(self):
        return self.frames
    func getSampleRate(self):
        return self.rate
    func getBitDepth(self):
        return self.bits
    func getChannelCount(self):
        return self.channels
    func getDuration(self):
        return self.frames / self.rate
    override func kinds(self):
        return ["SoundData", "Data", "Object"]

class Decoder extends Base:
    let bytes = nil
    let facts = []
    func init(self, what):
        self.bytes = sound_bytes(what)
        self.facts = sound_facts(self.bytes)
    func getDuration(self):
        return self.facts[0] / self.facts[1] if self.facts[0] != nil else -1
    func getSampleRate(self):
        return self.facts[1]
    func getChannelCount(self):
        return self.facts[2]
    func getBitDepth(self):
        return 16
    func decode(self):
        return nil
    func seek(self, t):
        return nil
    override func kinds(self):
        return ["Decoder", "Object"]
# [frames, rate, channels] of a WAV or Ogg Vorbis file; frames is nil for another format
func sound_facts(b):
    let n = len(b)
    if n > 58 and b[0] == 79 and b[1] == 103 and b[2] == 103 and b[3] == 83 and b[29] == 118 and b[30] == 111:      # OggS ... vorbis
        let i = n - 14
        while i > 0 and not (b[i] == 79 and b[i + 1] == 103 and b[i + 2] == 103 and b[i + 3] == 83):
            i -= 1
        let at = 0
        for k in range(6):
            at |= b[i + 6 + k] << (8 * k)
        return [at, b[40] | b[41] << 8 | b[42] << 16, b[39]]
    try:
        let i = wav.info(b)
        return [i.frames, i.sample_rate, i.channels]
    catch e:
        return [nil, 44100, 2]
func a_length(b):
    let i = sound_facts(b)
    return i[0] / i[1] if i[0] != nil else nil      # not known: it plays until it is stopped
func sound_bytes(what):
    if type(what) == "string":
        if not files.has(what):
            fail("Could not open file " .. what .. ". Does not exist.")
        return files.bytes(what)
    if is_instance(what, Data) or is_instance(what, Decoder):
        return what.bytes
    if is_instance(what, File):
        return files.bytes(what.name)
    fail("expected a file name, FileData or Decoder, not " .. type(what))
func sound_info(what):
    let i = sound_facts(sound_bytes(what))
    return [i[0] ?? 0, i[1], i[2]]
func a_newSource(what, mode = "static"):
    if is_instance(what, SoundData):
        return Source(what.getDuration(), "static")
    return Source(a_length(sound_bytes(what)), mode ?? "static")
func a_each(f, list):
    let l = flat(list)
    for s in playing.copy() if len(l) == 0 else l:
        f(s)
func a_volume(v):
    volume = v
export const audio = {
    newSource: a_newSource, play: (...s) => a_each(v => v.play(), s), stop: (...s) => a_each(v => v.stop(), s), pause: (...s) => a_each(v => v.pause(), s),
    setVolume: a_volume, getVolume: () => volume, getActiveSourceCount: () => len([s for s in playing if s.isPlaying()]), getSourceCount: () => len([s for s in playing if s.isPlaying()]),
    setPosition: (...a) => nil, setOrientation: (...a) => nil, setVelocity: (...a) => nil, setDistanceModel: m => nil}
export const sound = {newSoundData: (a, rate = 44100, bits = 16, channels = 2) => SoundData(a, rate ?? 44100, bits ?? 16, channels ?? 2), newDecoder: (a, size = nil) => Decoder(a)}

export const system = {
    getOS: () => "Windows" if sysm.platform == "windows" else "OS X" if sysm.platform == "macos" else "Linux", getProcessorCount: () => 1,
    getClipboardText: () => win.get_clipboard() if win != nil else "", setClipboardText: s => win.set_clipboard(s) if win != nil else nil,
    openURL: u => false, getPowerInfo: () => ["unknown", nil, nil], vibrate: (...a) => nil, hasBackgroundMusic: () => false}

# ---- input and window -------------------------------------------------------

func k_isDown(...k):
    for name in flat(k):
        if name in keys:
            return true
    return false
export const keyboard = {isDown: k_isDown, isScancodeDown: k_isDown, setKeyRepeat: on => set_repeat(on), hasKeyRepeat: () => key_repeat, setTextInput: (on, ...a) => set_text_input(on), hasTextInput: () => text_input,
    getKeyFromScancode: k => k, getScancodeFromKey: k => k, hasScreenKeyboard: () => false}
func set_repeat(on):
    key_repeat = on
func set_text_input(on):
    text_input = on
func m_isDown(...b):
    for n in flat(b):
        if n in buttons:
            return true
    return false
func m_setPosition(x, y):
    mouse_x = to_int(x)
    mouse_y = to_int(y)
func m_setVisible(on):
    mouse_visible = on
    if win != nil:
        win.set_cursor("arrow" if on else "none")
export class Cursor extends Base:
    let shape = "arrow"
    func init(self, shape):
        self.shape = shape
    func getType(self):
        return self.shape
    override func kinds(self):
        return ["Cursor", "Object"]
func m_setCursor(c = nil):
    cursor = c
    if win != nil and mouse_visible:
        let shape = "arrow" if c == nil else c.shape
        win.set_cursor({"arrow": "arrow", "ibeam": "ibeam", "wait": "wait", "waitarrow": "wait", "crosshair": "crosshair", "sizewe": "resize_h", "sizens": "resize_v", "sizeall": "move", "no": "no", "hand": "hand"}[shape] ?? "arrow")
func set_grabbed(on):
    mouse_grabbed = on
func set_relative(on):
    mouse_relative = on
export const mouse = {
    getPosition: () => [mouse_x, mouse_y], getX: () => mouse_x, getY: () => mouse_y, isDown: m_isDown, setPosition: m_setPosition, setX: x => m_setPosition(x, mouse_y), setY: y => m_setPosition(mouse_x, y),
    setVisible: m_setVisible, isVisible: () => mouse_visible, setGrabbed: set_grabbed, isGrabbed: () => mouse_grabbed, setRelativeMode: set_relative, getRelativeMode: () => mouse_relative,
    newCursor: (...a) => Cursor("arrow"), getSystemCursor: s => Cursor(s), setCursor: m_setCursor, getCursor: () => cursor, isCursorSupported: () => true}

func w_setMode(w, h, f = nil):
    let ww = to_int(w)
    let hh = to_int(h)
    if ww == 0 or hh == 0:
        ww = screen.width()
        hh = screen.height()
    if f != nil:
        flags = f
    if ww != screen.width() or hh != screen.height():
        screen = gfx.canvas(ww, hh)
        if win != nil:
            win.resize(ww, hh)
    mat = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0]
    scissor = nil
    retarget()
    return true
func w_title(s):
    caption = s
    if win != nil:
        win.set_title(s)
func w_flags():
    let out = {fullscreen: false, fullscreentype: "desktop", vsync: 1, msaa: 0, resizable: false, borderless: false, centered: true, display: 1, minwidth: 1, minheight: 1, highdpi: false, refreshrate: 60, x: 0, y: 0}
    for k, v in flags:
        out[k] = v
    return out
export const window = {
    setMode: w_setMode, updateMode: (w, h, f = nil) => w_setMode(w, h, f), getMode: () => [screen.width(), screen.height(), w_flags()], setTitle: w_title, getTitle: () => caption,
    setFullscreen: (on, how = nil) => false, getFullscreen: () => [false, "desktop"], getFullscreenModes: (d = 1) => listed([{width: 800, height: 600}, {width: 1280, height: 720}, {width: 1920, height: 1080}]),
    getDesktopDimensions: (d = 1) => [1920, 1080], getDisplayCount: () => 1, getDisplayName: (d = 1) => "display", isOpen: () => win != nil, close: () => quit_now(), hasFocus: () => focused, hasMouseFocus: () => focused,
    isVisible: () => true, isMinimized: () => false, isMaximized: () => false, minimize: () => nil, maximize: () => nil, restore: () => nil, requestAttention: (...a) => nil,
    setIcon: d => true, getIcon: () => nil, setPosition: (...a) => nil, getPosition: () => [0, 0, 1], setVSync: v => nil, getVSync: () => 1, getDPIScale: () => 1.0, toPixels: (...v) => v, fromPixels: (...v) => v,
    setDisplaySleepEnabled: on => nil, isDisplaySleepEnabled: () => true, showMessageBox: (...a) => box(a)}
func box(a):
    print(to_string(a[0]) .. ": " .. to_string(a[1]))
    return true

# ---- events and the frame loop ----------------------------------------------
func quit_now():
    running = false
export const event = {
    push: (name, ...a) => queue.append([name] + a), quit: (code = 0) => queue.append(["quit", code]), clear: () => queue.clear(), pump: () => nil,
    poll: () => take_queue(), wait: () => take_queue()}
func take_queue():
    let q = queue
    queue = []
    return q
# love.physics: Box2D; see lib_phys.c
export const physics = {
    newWorld: _phys.newWorld, newBody: _phys.newBody, newFixture: _phys.newFixture, newCircleShape: _phys.newCircleShape, newRectangleShape: _phys.newRectangleShape,
    newPolygonShape: _phys.newPolygonShape, newEdgeShape: _phys.newEdgeShape, newChainShape: _phys.newChainShape, newDistanceJoint: _phys.newDistanceJoint, newMouseJoint: _phys.newMouseJoint,
    newRevoluteJoint: _phys.newRevoluteJoint, newPrismaticJoint: _phys.newPrismaticJoint, newPulleyJoint: _phys.newPulleyJoint, newGearJoint: _phys.newGearJoint, newFrictionJoint: _phys.newFrictionJoint,
    newWeldJoint: _phys.newWeldJoint, newWheelJoint: _phys.newWheelJoint, newRopeJoint: _phys.newRopeJoint, newMotorJoint: _phys.newMotorJoint, getDistance: _phys.getDistance,
    getMeter: _phys.getMeter, setMeter: _phys.setMeter}
export const joystick = {getJoysticks: () => listed([]), getJoystickCount: () => 0, loadGamepadMappings: (...a) => false, setGamepadMapping: (...a) => false}
export const touch = {getTouches: () => listed([]), getPosition: id => [0, 0], getPressure: id => 1.0}

# a program with a frame loop of its own (Lua's love.run) takes the events one by one instead
let gather = false
func call(name, args):
    if gather:
        queue.append([name] + args)
        return nil
    let f = callbacks[name]
    if f != nil:
        return _love.call(f, args)
    return nil
# a window event as LÖVE callbacks
func deliver(ev):
    match ev["type"]:
        case "key_down":
            let rep = ev["repeat"] ?? false
            keys[ev["key"]] = true
            if not rep or key_repeat:
                call("keypressed", [ev["key"], ev["key"], rep])
        case "key_up":
            if ev["key"] in keys:
                delete(keys, ev["key"])
            call("keyreleased", [ev["key"], ev["key"]])
        case "text":
            if text_input:
                call("textinput", [ev["text"]])
        case "mouse_move":
            let dx = ev["x"] - mouse_x
            let dy = ev["y"] - mouse_y
            mouse_x = ev["x"]
            mouse_y = ev["y"]
            call("mousemoved", [mouse_x, mouse_y, dx, dy, false])
        case "mouse_down" | "mouse_up":
            let down = ev["type"] == "mouse_down"
            let b = [1, 3, 2][ev["button"] - 1]       # LÖVE numbers the right button 2, the middle one 3
            mouse_x = ev["x"]
            mouse_y = ev["y"]
            if down:
                buttons[b] = true
            elif b in buttons:
                delete(buttons, b)
            call("mousepressed" if down else "mousereleased", [mouse_x, mouse_y, b, false, ev["clicks"] ?? 1])
        case "wheel":
            call("wheelmoved", [0, -ev["dy"]])
        case "focus":
            focused = ev["on"]
            if not focused:
                for k in table.keys(keys):
                    delete(keys, k)
                    call("keyreleased", [k, k])
            call("focus", [focused])
        case "quit":
            queue.append(["quit", 0])
        case _:
            pass
func drain():
    while len(queue) > 0:
        let q = queue.remove_at(0)
        if q[0] == "quit":
            let stay = call("quit", [])
            if stay == nil or stay == false:
                exit_code = q[1] if len(q) > 1 and type(q[1]) == "int" else 0
                running = false
                return
        else:
            call(q[0], q[1:])

func frame():
    if screen == nil:
        return
    g_origin()
    if len(rts) > 0 or rts_ds != nil:
        g_setCanvas(nil)
    clear_all(back, nil, 0, 1.0)
    call("draw", [])
    if len(stack) > 0:
        stack.clear()
    if len(rts) > 0 or rts_ds != nil:
        g_setCanvas(nil)
    for how in pending_shots:
        shoot(how)
    pending_shots.clear()
func shoot(how):
    let d = ImageData(gfx.from_rgba(screen.rgba(), screen.width(), screen.height()))
    if type(how) == "string":
        d.encode("png", how)
    else:
        _love.call(how, [d])

# Open a window and run the program until it quits. options: width, height, title; backend ("native", or "headless": no window, a clock that
# advances dt = 1/60 s each frame); frames: stop after so many; events: {frame number: [window events]} for headless runs;
# on_frame(number, canvas): called after each frame; source / save: directories for love.filesystem. Returns the exit code.
# open(options) only opens the window (run does it otherwise), so that load-time code can ask for its size and draw on canvases
export func open(options = nil):
    let o = options ?? {}
    if "source" in o:
        files.set_source(o.source)
    if "save" in o:
        files.set_save(o.save)
    files.identity = o["identity"] ?? files.identity
    caption = o["title"] ?? caption
    let backend = o["backend"] ?? "native"
    screen = gfx.canvas(o["width"] ?? 800, o["height"] ?? 600)
    retarget()
    win = winlib.open(screen.width(), screen.height(), caption, backend)
    win.set_raw(true)
    if not mouse_visible:
        win.set_cursor("none")
    real = win.live
    started = time.monotonic() if real else 0.0
    clock = 0.0
    delta = 0.0
    fps_from = 0.0
    running = true
export func run(what = nil, options = nil):
    let o = options ?? {}
    for k, v in what ?? {}:
        callbacks[k] = v
    if win == nil:
        open(o)
    let step = o["dt"] ?? 1.0 / 60.0
    let limit = o["frames"] ?? -1
    let script = o["events"] ?? {}
    let on_frame = o["on_frame"]
    let n = 0
    defer finish()
    # one frame's events: into the callbacks, or (gather) into the queue
    func pump():
        if real:
            win.set_wait(0)
        else:
            win.feed_all(script[n] ?? [])
        gather = true
        for ev in win.poll():
            if ev["type"] != "tick":
                deliver(ev)
        gather = false
        if win.closed or not running:
            queue.append(["quit", 0])
    func present():
        for how in pending_shots:
            shoot(how)
        pending_shots.clear()
        win.present(screen)
        if on_frame != nil:
            on_frame(n, screen)
        n += 1
        if not real:
            delta = step
            clock += step
        if limit >= 0 and n > limit:
            running = false
    if "loop" in o:      # loop(pump, present) returns a function that is called until it gives a number, or the function's end
        n = 1
        let body = o["loop"](pump, present)
        if type(body) != "function":
            return exit_code
        while running:
            let r = body()
            if r != nil:
                return r if type(r) == "int" else 0
        return exit_code
    call("load", [listed(o["args"] ?? [])])
    if real:
        t_step()
    let due = now()
    while running and not win.closed and (limit < 0 or n < limit):
        n += 1
        if real:
            win.set_wait(0)
        else:
            win.feed_all(script[n] ?? [])
        for ev in win.poll():
            if ev["type"] != "tick":
                deliver(ev)
        drain()
        if not running:
            break
        if real:
            t_step()
        else:
            delta = step
            clock += step
            t_step()
        call("update", [delta])
        frame()
        win.present(screen)
        if on_frame != nil:
            on_frame(n, screen)
        if real:      # up to 60 frames a second
            due += 1.0 / 60.0
            let t = now()
            if due > t:
                time.sleep(due - t)
            else:
                due = t
    return exit_code
export func close_window():
    finish()
func finish():
    running = false
    if win != nil:
        win.close()
        win = nil
    table.clear(keys)
    table.clear(buttons)

func set_callback(name, f):
    callbacks[name] = f
