# window: the platform layer between a gui.App and a display. A Backend owns one window: it delivers
# input events (the same dicts gui.mouse_move() etc. build), shows finished frames and receives the
# mouse-pointer shape. Backends are looked up by name; "headless" (an in-memory display that scripts
# feed with events and that keeps every presented frame's hash) is always present. "x11" (Linux/BSD) and "win32" (Windows) are native
# windows (need --allow-window); "native" picks the one for this platform. Other backends (Cocoa, framebuffer)
# register themselves with register().
#
#   import window
#   let win = window.open(320, 200, "demo")
#   win.feed(gui.mouse_down(10, 10))
#   window.run(app, win)
import gfx
import gui
import sys
import time
import _x11
import _win32
import _android

# Interface every backend implements.
export class Backend:
    let name = "none"
    let width = 0
    let height = 0
    let title = ""
    let closed = false
    # true for a backend backed by a host window: run() keeps waiting for events instead of stopping when none are queued
    let live = false
    func init(self):
        self.name = "none"
    func open(self, w, h, title):
        self.width = w
        self.height = h
        self.title = title
    # events that arrived since the last call (oldest first)
    func poll(self):
        return []
    # show a finished frame (a gfx canvas of the window size)
    func present(self, canvas):
        return nil
    # show a frame of which only `rects` ([[x0, y0, x1, y1], ...]; nil: everything) changed since the last one
    func present_rects(self, canvas, rects):
        self.present(canvas)
    # how long poll() may wait for input: milliseconds until the app wants its next tick, or -1 for as long as it likes
    func set_wait(self, ms):
        return nil
    # the host pointer shape: "arrow", "ibeam", "hand", ... or "none" when the app draws its own
    func set_cursor(self, name):
        return nil
    func get_clipboard(self):
        return ""
    func set_clipboard(self, s):
        return nil
    func set_title(self, s):
        self.title = s
    # give the window another size; the frames shown from now on have it too
    func resize(self, w, h):
        self.width = w
        self.height = h
    # also report key_down {key, code, repeat} / key_up {key, code} under the keys' own names, and focus {on}
    func set_raw(self, on):
        return nil
    # what games ask of a window ("full", "move", "icon", ...; see src/lib/x11_ctl.inc); nil where it means nothing
    func ctl(self, what, ...a):
        return nil
    func close(self):
        self.closed = true

# An in-memory display: deterministic, needs no host support.
export class Headless extends Backend:
    let pending = []
    let frames = 0
    let hashes = []
    let last = nil
    let cursor = "arrow"
    let clip = ""
    let keep = 16
    override func init(self):
        self.name = "headless"
    func feed(self, ev):
        self.pending.append(ev)
        return self
    func feed_all(self, evs):
        for ev in evs:
            self.pending.append(ev)
        return self
    override func poll(self):
        let out = self.pending
        self.pending = []
        return out
    override func present(self, canvas):
        self.frames += 1
        self.last = canvas
        self.hashes.append(canvas.hash())
        if len(self.hashes) > self.keep:
            self.hashes.remove_at(0)
    override func set_cursor(self, name):
        self.cursor = name
    override func get_clipboard(self):
        return self.clip
    override func set_clipboard(self, s):
        self.clip = s
    func screenshot(self, path):
        self.last.save_png(path)

# Shared by the backends that show a real host window. A native object `win` (from _x11 / _win32) does the host
# work; poll() waits up to `wait_ms` for input and adds a "tick" event about every `tick_ms` so animations advance.
# Needs --allow-window (never with --deterministic).
export class Native extends Backend:
    let win = nil
    let wait_ms = 16
    let tick_ms = 16
    let max_wait = 1000      # the longest sleep when nothing on screen moves
    let next_ms = 0
    let last = 0.0
    let shape = ""
    override func init(self):
        self.name = "native"
        self.live = true
    # subclasses return the host window object
    func host_open(self, w, h, title):
        throw error("RuntimeError", "no host window on this platform")
    override func open(self, w, h, title):
        self.width = w
        self.height = h
        self.title = title
        self.win = self.host_open(w, h, title)
        self.last = time.monotonic()
    override func poll(self):
        if self.closed:
            return []
        let evs = self.win.poll(self.next_ms if self.next_ms > self.wait_ms else self.wait_ms)
        let now = time.monotonic()
        let ms = to_int((now - self.last) * 1000.0)
        if ms >= self.tick_ms:
            # the clock moves on before the events that arrived now are handled: what they start begins at the right time
            self.last += ms / 1000.0
            return [gui.tick(ms)] + evs if len(evs) > 0 else [gui.tick(ms)]
        return evs
    override func set_wait(self, ms):
        self.next_ms = self.max_wait if ms < 0 or ms > self.max_wait else ms
    override func present(self, canvas):
        self.win.present(canvas)
    override func set_cursor(self, name):
        if name != self.shape:
            self.shape = name
            self.win.set_cursor(name)
    override func get_clipboard(self):
        return self.win.get_clipboard()
    override func set_clipboard(self, s):
        self.win.set_clipboard(s)
    override func set_title(self, s):
        self.title = s
        self.win.set_title(s)
    override func resize(self, w, h):
        self.width = w
        self.height = h
        self.win.resize(w, h)
    override func set_raw(self, on):
        self.win.set_raw(on)
    override func ctl(self, what, ...a):
        return self.win.ctl(what, ...a)
    override func close(self):
        if not self.closed:
            self.win.close()
        self.closed = true

# X11 window (Linux/BSD): libX11 is loaded at run time and DISPLAY must reach an X server.
export class X11 extends Native:
    override func init(self):
        self.name = "x11"
        self.live = true
    override func host_open(self, w, h, title):
        return _x11.open(w, h, title)
    override func present_rects(self, canvas, rects):
        if rects == nil:
            self.win.present(canvas)
        else:
            for r in rects:
                self.win.present(canvas, r[0], r[1], r[2] - r[0], r[3] - r[1])

# Win32 window (Windows).
export class Win32 extends Native:
    override func init(self):
        self.name = "win32"
        self.live = true
    override func host_open(self, w, h, title):
        return _win32.open(w, h, title)

# The screen of an Android app.
export class Android extends Native:
    override func init(self):
        self.name = "android"
        self.live = true
    override func host_open(self, w, h, title):
        return _android.open(w, h, title)

func native_backend():
    if sys.platform == "android":
        return Android()
    if sys.platform == "windows":
        return Win32()
    return X11()

const FACTORIES = {headless: () => Headless(), x11: () => X11(), win32: () => Win32(), android: () => Android(), native: native_backend}

# register(name, factory): factory() returns a Backend. Replaces an earlier backend of that name.
export func register(name, factory):
    FACTORIES[name] = factory

export func backends():
    let out = []
    for k, v in FACTORIES:
        out.append(k)
    out.sort()
    return out

export func available(name):
    return name in FACTORIES

# Open a window of w x h pixels on the named backend ("headless" unless a native one is registered).
export func open(w, h, title = "", backend = "headless"):
    if not (backend in FACTORIES):
        throw error("ValueError", "window backend '" .. backend .. "' is not available in this build (have: " .. backends().join(", ") .. ")")
    let b = FACTORIES[backend]()
    b.open(w, h, title)
    return b

# Drive `app` from the window until it quits, the window closes, or max_frames frames were shown
# (max_frames < 0: no limit; when the backend has no more events the loop ends too unless `idle`
# is given, which is called each time the event queue ran dry and returns false to stop).
export func run(app, win, max_frames = -1, idle = nil):
    let shown = 0
    app.show_cursor = win.name == "headless" or app.show_cursor
    while app.running and not win.closed:
        win.set_wait(0 if app.needs_draw else app.next_wake())
        let evs = win.poll()
        if len(evs) == 0 and not win.live:
            if idle == nil or not idle(app, win):
                break
        for ev in evs:
            if ev.type == "quit":
                win.close()
                break
            app.dispatch(ev)
            app.pump()
        if app.needs_draw:
            app.draw()
            win.present_rects(app.canvas, app.last_rects)
            win.set_cursor("none" if app.show_cursor else app.cursor_name())
            shown += 1
            if max_frames >= 0 and shown >= max_frames:
                break
    return shown
