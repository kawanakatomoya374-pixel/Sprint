# ---- love.image, love.filesystem, love.timer, ... ----------------
func i_newImageData(a, h = nil, format = nil, data = nil):
    if type(a) != "int" and type(a) != "float":
        if is_instance(a, ImageData):
            return a.clone()
        return image_data(a, true)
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
export const timer = {getTime: now, getDelta: () => delta, getFPS: () => fps, getAverageDelta: () => 1.0 / fps if fps > 0 else delta, step: t_step}

# ---- events and the frame loop ----------------------------------------------
func quit_now():
    running = false
func e_push(name = nil, ...a):
    name = need_name(name, 1, "push")
    for i, v in a:
        if v == nil:           # what follows does not count
            a = a[:i]
            break
        if not storable(v):
            fail(f"Argument {i + 2} can't be stored safely\nExpected boolean, number, string or userdata.")
    queue.append([name] + a)
    return true
func storable(v):
    let t = type(v)
    if t == "table" and not is_instance(v, Base):
        for k, x in v:
            if not storable(k) or not storable(x):
                return false
        return true
    return t != "function" and t != "closure" and t != "class"
func e_quit(...a):
    queue.append(["quit"] + (a if len(a) > 0 else [0]))
    return true
export const event = {
    push: e_push, quit: e_quit, clear: () => queue.clear(), pump: () => on_pump() if on_pump != nil else nil,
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

# a program with a frame loop of its own (Lua's love.run) takes the events one by one instead
let gather = false
# dispatcher(name) -> the function for an event whose handler the program has replaced or added itself (Lua's love.handlers), or nil
let dispatcher = nil
export func set_dispatcher(f):
    dispatcher = f
func call(name, args):
    if gather:
        queue.append([name] + args)
        return nil
    if dispatcher != nil:
        let own = dispatcher(name)
        if own != nil:
            return _love.call(own, args)
    let f = callbacks[name]
    if f != nil:
        return _love.call(f, args)
    return nil
# a window event as LÖVE callbacks
func deliver(ev):
    match ev["type"]:
        case "key_down":
            let rep = ev["repeat"] ?? false
            let k = key_named(ev["key"])
            let sc = scancode_of(ev, k)
            keys[k] = true
            scans[sc] = true
            if not rep or key_repeat:
                call("keypressed", [k, sc, rep])
        case "key_up":
            let k = key_named(ev["key"])
            let sc = scancode_of(ev, k)
            if k in keys:
                delete(keys, k)
            if sc in scans:
                delete(scans, sc)
            call("keyreleased", [k, sc])
        case "text":
            if text_input:
                call("textinput", [ev["text"]])
        case "mouse_move":
            let dx = ev["dx"]
            let dy = ev["dy"]
            if dx != nil:          # relative mode: how far the mouse went
                mouse_x = clamped(mouse_x + dx, 0, screen.width() - 1)
                mouse_y = clamped(mouse_y + dy, 0, screen.height() - 1)
            else:
                dx = ev["x"] - mouse_x if mouse_met else 0
                dy = ev["y"] - mouse_y if mouse_met else 0
                mouse_met = true
                mouse_x = ev["x"]
                mouse_y = ev["y"]
            call("mousemoved", [mouse_x, mouse_y, dx, dy, false])
        case "mouse_down" | "mouse_up":
            let down = ev["type"] == "mouse_down"
            let b = [1, 3, 2, 4, 5][min2(ev["button"], 5) - 1]       # LÖVE numbers the right button 2, the middle one 3
            mouse_x = ev["x"]
            mouse_y = ev["y"]
            if down:
                buttons[b] = true
            elif b in buttons:
                delete(buttons, b)
            call("mousepressed" if down else "mousereleased", [mouse_x, mouse_y, b, false, ev["clicks"] ?? 1])
        case "wheel":
            call("wheelmoved", [ev["dx"] ?? 0, -ev["dy"]])
        case "focus":
            focused = ev["on"]
            if not focused:
                for k in table.keys(keys):
                    delete(keys, k)
                    call("keyreleased", [k, k])
                table.clear(scans)
            call("focus", [focused])
        case "mouse_over":
            hovered = ev["on"]
            call("mousefocus", [hovered])
        case "visible":
            seen = ev["on"]
            call("visible", [seen])
        case "resize":
            if ev["w"] != screen.width() or ev["h"] != screen.height():
                win.ctl("fit", ev["w"], ev["h"])
                win.width = ev["w"]
                win.height = ev["h"]
                new_screen(ev["w"], ev["h"])
                call("resize", [ev["w"], ev["h"]])
        case "drop":
            if ev["directory"]:
                call("directorydropped", [ev["path"]])
            else:
                call("filedropped", [DroppedFile(ev["path"])])
        case "touch":
            touch_event(ev)
        case "displayrotated":
            call("displayrotated", [1, ev["orientation"]])
        case "lowmemory":
            call("lowmemory", [])
        case "joystick":
            j_deliver(ev["event"])
        case "quit":
            queue.append(["quit", 0])
        case _:
            pass
func drain():
    while len(queue) > 0:
        let q = queue.remove_at(0)
        if len(q) == 0 or q[0] == nil:
            continue
        if q[0] == "quit":
            let stay = call("quit", [])
            if stay == nil or stay == false:
                exit_code = q[1] if len(q) > 1 and type(q[1]) in ["int", "string"] else 0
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
    _gl.opaque(d.px)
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
    flags = read_flags(o["flags"], FLAGS)
    if "source" in o:
        files.set_source(o.source)
    if "save" in o:
        files.set_save(o.save)
    files.identity = o["identity"] ?? files.identity
    caption = o["title"] ?? caption
    let backend = o["backend"] ?? "native"
    screen = gfx.canvas(o["width"] ?? 800, o["height"] ?? 600)
    retarget()
    real = backend != "headless"
    focused = not real
    hovered = not real
    started = time.monotonic() if real else 0.0
    if "windowless" not in o:          # (love.window.setMode opens it later)
        win = winlib.open(screen.width(), screen.height(), caption, backend)
        win.set_raw(true)
        use_gpu()
        if gpu > 0:
            new_screen(screen.width(), screen.height())
        show_cursor()
        if flags.fullscreen:
            set_window(screen.width(), screen.height(), flags)
        else:
            apply_flags(true, nil, screen.width(), screen.height())
    clock = 0.0
    snd_at = 0.0
    delta = 0.0
    fps_from = 0.0
    running = true
export func run(what = nil, options = nil):
    let o = options ?? {}
    for k, v in what ?? {}:
        callbacks[k] = v
    if win == nil and "windowless" not in o:
        open(o)
    let step = o["dt"] ?? 1.0 / 60.0
    let limit = o["frames"] ?? -1
    let script = o["events"] ?? {}
    let on_frame = o["on_frame"]
    let n = 0
    defer finish()
    # one frame's events: into the callbacks, or (gather) into the queue
    func pump():
        gather = true
        for ev in polled(script, n):
            if ev["type"] != "tick":
                deliver(ev)
        j_poll()
        gather = false
        turns()
        if win != nil and win.closed or not running:
            queue.append(["quit", 0])
    func present():
        for how in pending_shots:
            shoot(how)
        pending_shots.clear()
        if win != nil:
            win.present(screen)
        if on_frame != nil:
            on_frame(n, screen)
        n += 1
        if real:
            if (flags["vsync"] ?? 1) != 0:
                hold_back()
        else:
            delta = step
            clock += step
        if limit >= 0 and n > limit:
            running = false
    # f() returns a function that is called until it gives a number
    func own_loop(f):
        n = max2(n, 1)
        on_present = present
        let body = f()
        if type(body) in ["int", "float"]:
            return to_int(body)
        if type(body) == "string":
            return body
        if type(body) != "function":
            return exit_code
        while running:
            let r = body()
            if type(r) == "array":
                r = r[0]
            if r != nil and r != false:
                return to_int(r) if type(r) in ["int", "float"] else r if type(r) == "string" else 0
        return exit_code
    func count(k):
        n += k
        return n
    # a frame that is shown before the loop begins (a picture while the game loads)
    func present_early():
        if win != nil:
            win.present(screen)
    func usual_loop():
        return frames(o, step, limit, script, on_frame, () => n, func(): count(1))
    func whole_run():
        on_pump = pump
        on_present = present_early
        if "before" in o:
            o["before"]()
        let own = o["loop"]() if "loop" in o else nil
        return own_loop(own) if own != nil else usual_loop()
    if "on_error" not in o:
        return whole_run()
    try:
        return whole_run()
    catch e:
        running = true
        let r = own_loop(func(): o["on_error"](e))
        return 1 if r == 0 else r
# the events since the last frame; script: {frame: events} of a headless run
func polled(script, n):
    if win == nil:
        return []
    if real:
        win.set_wait(0)
    else:
        win.feed_all(script[n] ?? [])
    return win.poll()
# up to 60 frames a second, unless presenting them already waits for the screen
let due = 0.0
let last_frame = 0.0
let quick = 0          # frames that came too fast one after another: the screen does not hold them back after all
func hold_back():
    let t = now()
    if gpu == 2 and quick < 20:
        quick = quick + 1 if t - last_frame < 0.003 else 0
        last_frame = t
        due = t
        return
    due += 1.0 / 60.0
    if due > t:
        t_sleep(due - t)
    else:
        due = t
# the frame loop of a program that has none of its own; count() is the number of the frame that begins
func frames(o, step, limit, script, on_frame, at, count):
    call("load", [listed(o["args"] ?? [])])
    if real:
        t_step()
    due = now()
    while running and (win == nil or not win.closed) and (limit < 0 or at() < limit):
        let n = count()
        for ev in polled(script, n):
            if ev["type"] != "tick":
                deliver(ev)
        j_poll()
        drain()
        if not running:
            break
        if real:
            t_step()
        else:
            delta = step
            clock += step
            t_step()
        turns()
        call("update", [delta])
        frame()
        if win != nil:
            win.present(screen)
        if on_frame != nil:
            on_frame(n, screen)
        if real and gpu > 0 and (flags["vsync"] ?? 1) == 0:
            t_sleep(0.001)
        elif real:
            hold_back()
    return exit_code
# whether the use of deprecated functions is reported
export func warnings(on = nil):
    if on != nil:
        need_bool(on, 1, "setDeprecationOutput")
        warnings_on = on
        return nil
    return warnings_on
export func close_window():
    finish()
func finish():
    running = false
    on_pump = nil
    on_present = nil
    close_sound()
    sticks = []
    all_sticks = []
    threads = []
    named = {}
    if win != nil:
        win.close()
        win = nil
        no_gpu()
    table.clear(keys)
    table.clear(buttons)
    table.clear(scans)
    table.clear(fingers)

func set_callback(name, f):
    callbacks[name] = f
