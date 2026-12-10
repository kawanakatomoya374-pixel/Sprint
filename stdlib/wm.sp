# wm: a desktop environment on top of gui - overlapping windows with title bars (drag, resize, close,
# minimise, maximise), a taskbar, desktop icons, a software mouse pointer and a terminal widget that
# runs a proc.Shell. Everything is drawn into the App canvas, so it works headless and its output is
# deterministic; hand the Desktop to window.run() to show it on a backend.
#
#   import wm
#   let d = wm.Desktop(320, 200)
#   let f = d.open_window("Hello", 20, 20, 160, 90, gui.Label("hi"))
import gfx
import gui
import proc
import str

const THEME = gui.THEME
const TB = 16
const MB = 12                # the menu bar along the top
const DOCK_H = 34            # the dock along the bottom (icons and the margin under them)
const ICON = 22
const BORDER = 2
const GRIP = 10

func imax(a, b):
    return a if a > b else b

func imin(a, b):
    return a if a < b else b

func clampi(v, lo, hi):
    return lo if v < lo else (hi if v > hi else v)

# a top-level window: title bar, content area, buttons, resize grip
# true when the desktop is composed by the GPU from layers (a window then has a picture of its own, the shadow is the GPU's job)
let LAYERED = false
export func set_layered(on):
    LAYERED = on

export class Frame extends gui.Widget:
    let title = ""
    let content = nil
    let state = "normal"
    let saved = [0, 0, 0, 0]
    let active = false
    let mode = ""
    let grab = [0, 0]
    let min_w = 80
    let min_h = 40
    let resizable = true
    let on_close = nil
    let desktop = nil
    let lid = 0                        # the id of its layer (a compositing desktop)
    let ldirty = false                 # its layer must be drawn again
    override func init(self, title, x, y, w, h, content = nil):
        super(x, y, w, h)
        self.title = title
        self.shape_round(6)
        self.context = f => f.window_menu()
        if content != nil:
            self.set_content(content)
    # a right click on the title bar: the window menu (nil elsewhere, so the window's content keeps its own menus)
    func window_menu(self):
        let app = self.app
        if app == nil or self.desktop == nil or self.part_at(app.ctx_x - self.abs_x(), app.ctx_y - self.abs_y()) != "title":
            return nil
        let d = self.desktop
        let f = self
        return [["Restore" if f.state == "max" else "Maximize", a => d.toggle_max(f)], ["Minimize", a => d.minimize(f)], "-", ["Close", a => d.close_frame(f)]]
    func set_content(self, wd):
        if self.content != nil:
            self.children = []
        self.content = wd
        self.add(wd)
        self.relayout()
    override func layout(self):
        if self.content != nil:
            let c = self.content
            c.x = BORDER
            c.y = TB
            c.w = self.w - 2 * BORDER
            c.h = self.h - TB - BORDER
            c.pw = c.w
            c.ph = c.h
            c.layout()
    # which part of the window a point (relative to its corner) is in: the title bar carries the three buttons at its right end (minimise, maximise, close), the title at its left
    func part_at(self, px, py):
        if py < TB:
            if px >= self.w - 18:
                return "close"
            if px >= self.w - 36:
                return "max"
            if px >= self.w - 54:
                return "min"
            return "title"
        if self.resizable and self.state == "normal" and px >= self.w - GRIP and py >= self.h - GRIP:
            return "grip"
        return "body"
    # the title bar and the grip belong to the frame even where the content reaches under them
    override func pick(self, px, py):
        if not self.visible or not self.contains(px, py):
            return nil
        if self.part_at(px - self.abs_x(), py - self.abs_y()) != "body":
            return self
        return super.pick(px, py)
    override func cursor_kind(self):
        if self.pointer != nil:
            return self.pointer
        if self.app == nil:
            return "arrow"
        let p = self.part_at(self.app.mx - self.abs_x(), self.app.my - self.abs_y())
        if self.mode == "move":
            return "move"
        return "resize_h" if p == "grip" or self.mode == "resize" else "arrow"
    override func on_mouse_down(self, px, py, button):
        let p = self.part_at(px - self.abs_x(), py - self.abs_y())
        self.mode = p
        self.grab = [px - self.x, py - self.y]
        if p == "grip":
            self.mode = "resize"
            self.grab = [px - self.x - self.w, py - self.y - self.h]
        elif p == "title":
            self.mode = "move"
            if self.app != nil and self.app.clicks == 2 and self.resizable:
                self.mode = ""
                self.desktop.toggle_max(self)
        self.dirty()
    override func on_drag(self, px, py):
        if self.desktop == nil:
            return nil
        let area = self.desktop.work_area()
        if self.mode == "move" and self.state == "normal":
            if LAYERED:
                # the window has a picture of its own: moving it only changes where the GPU puts it
                self.x = clampi(px - self.grab[0], 40 - self.w, area[2] - 40)
                self.y = clampi(py - self.grab[1], area[1], area[1] + area[3] - TB)
                self.desktop.stack_changed = true
                return nil
            self.dirty()
            self.x = clampi(px - self.grab[0], 40 - self.w, area[2] - 40)
            self.y = clampi(py - self.grab[1], area[1], area[1] + area[3] - TB)
            self.dirty()
        elif self.mode == "resize":
            self.w = imax(self.min_w, px - self.grab[0] - self.x)
            self.h = imax(self.min_h, py - self.grab[1] - self.y)
            self.pw = self.w
            self.ph = self.h
            self.relayout()
            self.dirty()
    override func on_mouse_up(self, px, py, button, inside):
        let p = self.part_at(px - self.abs_x(), py - self.abs_y())
        let m = self.mode
        self.mode = ""
        if p == m:
            if m == "close":
                self.desktop.close_frame(self)
            elif m == "max":
                self.desktop.toggle_max(self)
            elif m == "min":
                self.desktop.minimize(self)
        self.dirty()
    override func draw_self(self, c, ax, ay):
        if not LAYERED:
            c.set_alpha(70 if self.active else 40)
            c.fill_round_rect(ax + 1, ay + 4, self.w, self.h, 6, THEME.shadow)
            c.set_alpha(255)
        c.fill_round_rect(ax, ay, self.w, self.h, 6, THEME.panel)
        # a flat title bar in the accent colour while the window is active (the same round corners as the window)
        c.fill_round_rect(ax, ay, self.w, TB + 4, 6, THEME.accent if self.active else THEME.border)
        c.fill_rect(ax, ay + TB - 2, self.w, 6, THEME.panel)
        c.round_rect(ax, ay, self.w, self.h, 6, THEME.border)
        c.text(ax + 6, ay + 4, gui.fit_text(self.title, self.w - 66), 0xffffff if self.active else THEME.dim)
        let fg = 0xffffff if self.active else THEME.dim
        # the buttons: minimise (a bar), maximise (a square, two for a maximised window), close (a cross on red)
        let bx = ax + self.w - 54
        c.fill_rect(bx + 6, ay + 10, 6, 1, fg)
        c.rect(bx + 24, ay + 5, 7, 7, fg)
        if self.state == "max":
            c.rect(bx + 22, ay + 7, 7, 7, fg)
        c.fill_round_rect(ax + self.w - 18, ay, 18, TB + 2, 6, 0xc0392b if self.active else THEME.border)
        c.fill_rect(ax + self.w - 18, ay, 8, TB + 2, 0xc0392b if self.active else THEME.border)
        c.line(ax + self.w - 13, ay + 5, ax + self.w - 7, ay + 11, 0xffffff)
        c.line(ax + self.w - 7, ay + 5, ax + self.w - 13, ay + 11, 0xffffff)
        if self.resizable and self.state == "normal":
            c.line(ax + self.w - 4, ay + self.h - 9, ax + self.w - 9, ay + self.h - 4, THEME.dim)
            c.line(ax + self.w - 4, ay + self.h - 6, ax + self.w - 6, ay + self.h - 4, THEME.dim)
    override func draw(self, c):
        if not self.visible:
            return nil
        let ax = self.abs_x()
        let ay = self.abs_y()
        self.draw_self(c, ax, ay)
        c.set_clip(ax + BORDER, ay + TB, self.w - 2 * BORDER, self.h - TB - BORDER)
        self.draw_kids(c, ax, ay)
        c.clear_clip()

# the menu bar along the top: the system menu (the logo opens the Start menu), the name of the active window, the clock on the right
const START_W = 60

export class TopBar extends gui.Widget:
    let desktop = nil
    let clock = ""
    override func init(self, desktop, w, h):
        super(0, 0, w, h)
        self.desktop = desktop
    override func on_mouse_down(self, px, py, button):
        if px - self.abs_x() < START_W:
            self.desktop.open_start()
    override func cursor_kind(self):
        return "arrow"
    override func draw_self(self, c, ax, ay):
        c.fill_rect(ax, ay, self.w, self.h, THEME.panel)
        c.fill_rect(ax, ay + self.h - 1, self.w, 1, THEME.border)
        if self.desktop.start_open():
            c.fill_round_rect(ax + 2, ay + 1, START_W - 4, self.h - 2, 3, THEME.accent)
        # the logo: a rounded tile with a bolt
        c.fill_round_rect(ax + 5, ay + 2, 8, 8, 2, THEME.accent_dark if self.desktop.start_open() else THEME.accent)
        c.line(ax + 10, ay + 3, ax + 7, ay + 6, 0xffffff)
        c.line(ax + 7, ay + 6, ax + 11, ay + 6, 0xffffff)
        c.line(ax + 11, ay + 6, ax + 8, ay + 9, 0xffffff)
        c.text(ax + 16, ay + 2, "Sprint", 0xffffff if self.desktop.start_open() else THEME.text)
        let t = self.desktop.top()
        if t != nil and t.active:
            c.text(ax + START_W + 8, ay + 2, gui.fit_text(t.title, self.w - 160), THEME.text)
        let cw = gfx.text_advance(self.clock)
        c.text(ax + self.w - cw - 6, ay + 2, self.clock, THEME.text)

# ---- the icons of the dock: each program has a small picture drawn with a few shapes ----
const ICON_COLORS = {"Terminal": [0x2b3440, 0x0d1117], "Files": [0x6cb4ff, 0x2f7de1], "Notes": [0xffe27a, 0xf0b429], "System": [0x4ad295, 0x1f9d6b], "Paint": [0xff8fa3, 0xe04f7a],
                     "Calendar": [0xffffff, 0xe6e8ee], "Calculator": [0x4a4f5a, 0x23262d], "About": [0x8ab4ff, 0x4a77d8], "Demo": [0xc79bff, 0x7b4fd0], "Explorer": [0x7fe0ff, 0x2a9fd6],
                     "Shell": [0x333b47, 0x11151b], "Linux display": [0x5b6472, 0x2a2f38], "Settings": [0xb5bcc9, 0x7a8394], "Images": [0x8be0a8, 0x2f9e6a], "Audio": [0xff9a62, 0xe05a2b], "Video": [0xa78bff, 0x5a3fd1], "Minecraft": [0x8fd16a, 0x4a8c2e]}

export func draw_app_icon(c, name, x, y, s):
    let cols = ICON_COLORS[name] if name in ICON_COLORS else [0xb0b8c8, 0x6a7385]
    c.fill_round_rect(x + 1, y + 2, s, s, 6, 0x000000) if false else nil
    c.fill_round_rect(x, y, s, s, 6, cols[1])
    c.gradient_rect(x + 1, y + 1, s - 2, s // 2, cols[0], cols[1], 1)
    c.round_rect(x, y, s, s, 6, 0x00000040 if false else THEME.border)
    let cx = x + s // 2
    let cy = y + s // 2
    if name == "Terminal" or name == "Shell":
        c.line(x + 6, y + 7, x + 10, y + 11, 0x7CFC98)
        c.line(x + 10, y + 11, x + 6, y + 15, 0x7CFC98)
        c.line(x + 12, y + 15, x + 17, y + 15, 0x7CFC98)
    elif name == "Files":
        c.fill_round_rect(x + 4, y + 7, 14, 10, 2, 0xfff3c4)
        c.fill_rect(x + 4, y + 6, 6, 3, 0xfff3c4)
        c.fill_rect(x + 4, y + 10, 14, 7, 0xffd166)
    elif name == "Notes":
        for i in range(4):
            c.line(x + 6, y + 7 + i * 3, x + 16, y + 7 + i * 3, 0x8a6d1d)
    elif name == "System":
        c.fill_rect(x + 5, y + 13, 3, 5, 0xffffff)
        c.fill_rect(x + 10, y + 9, 3, 9, 0xffffff)
        c.fill_rect(x + 15, y + 5, 3, 13, 0xffffff)
    elif name == "Paint":
        c.fill_circle(cx, cy, 7, 0xffffff)
        c.fill_circle(cx - 3, cy - 2, 2, 0xe74c3c)
        c.fill_circle(cx + 2, cy - 3, 2, 0x3498db)
        c.fill_circle(cx + 3, cy + 2, 2, 0x2ecc71)
    elif name == "Calendar":
        c.fill_rect(x + 1, y + 1, s - 2, 6, 0xe74c3c)
        c.text(x + 7, y + 9, "31", 0x222222)
    elif name == "Calculator":
        for r in range(3):
            for k in range(3):
                c.fill_rect(x + 5 + k * 5, y + 9 + r * 4, 3, 2, 0xffffff)
        c.fill_rect(x + 5, y + 4, 13, 3, 0x7CFC98)
    elif name == "About":
        c.fill_circle(cx, cy, 7, 0xffffff)
        c.fill_rect(cx - 1, cy - 1, 2, 5, 0x4a77d8)
        c.fill_rect(cx - 1, cy - 4, 2, 2, 0x4a77d8)
    elif name == "Demo":
        c.fill_triangle(cx, y + 4, x + 5, y + 17, x + 17, y + 17, 0xffffff)
    elif name == "Explorer":
        c.circle(cx, cy, 7, 0xffffff)
        c.line(cx - 4, cy + 4, cx + 4, cy - 4, 0xffffff)
        c.fill_circle(cx, cy, 2, 0xffffff)
    elif name == "Linux display":
        c.fill_round_rect(x + 3, y + 5, 16, 11, 2, 0x0d1117)
        c.rect(x + 3, y + 5, 16, 11, 0xdfe6f0)
        c.fill_rect(x + 8, y + 17, 6, 2, 0xdfe6f0)
    elif name == "Settings":
        c.fill_circle(cx, cy, 6, 0xf5f7fb)
        c.fill_circle(cx, cy, 2, cols[1])
        c.fill_rect(cx - 1, y + 3, 2, 3, 0xf5f7fb)
        c.fill_rect(cx - 1, y + s - 6, 2, 3, 0xf5f7fb)
        c.fill_rect(x + 3, cy - 1, 3, 2, 0xf5f7fb)
        c.fill_rect(x + s - 6, cy - 1, 3, 2, 0xf5f7fb)
    elif name == "Images":
        c.fill_circle(x + 15, y + 8, 2, 0xfff3a0)
        c.fill_triangle(x + 3, y + 18, x + 9, y + 9, x + 14, y + 18, 0xffffff)
        c.fill_triangle(x + 10, y + 18, x + 15, y + 12, x + 20, y + 18, 0xdff7e8)
    elif name == "Audio":
        c.fill_circle(x + 9, y + 15, 3, 0xffffff)
        c.fill_rect(x + 11, y + 5, 2, 11, 0xffffff)
        c.line(x + 12, y + 5, x + 17, y + 8, 0xffffff)
    elif name == "Video":
        c.fill_triangle(x + 8, y + 5, x + 8, y + 17, x + 18, y + 11, 0xffffff)
    elif name == "Minecraft":
        c.fill_rect(x + 4, y + 7, 15, 12, 0x8a5a2b)
        c.fill_rect(x + 4, y + 7, 15, 5, 0x5fb23c)
        c.fill_rect(x + 7, y + 14, 3, 3, 0x6b4520)
        c.fill_rect(x + 13, y + 15, 3, 3, 0x6b4520)

# the dock along the bottom: one icon per program; a dot under an icon says the program has windows open; a click opens the program or brings its window up
export class Dock extends gui.Widget:
    let desktop = nil
    let items = []
    override func init(self, desktop, w, h):
        super(0, 0, w, h)
        self.desktop = desktop
        self.items = []
        self.context = d => d.item_menu()
    # a right click on an icon: open it, or close its windows (nil on the empty part of the strip: the desktop's own menu)
    func item_menu(self):
        let app = self.app
        let i = self.index_at(app.ctx_x)
        if i < 0:
            return nil
        let it = self.items[i]
        let d = self.desktop
        return [["Open", a => it.on_open(nil)], ["Close its windows", a => [d.close_frame(f) for f in self.windows_of(it)]]]
    func add_item(self, label, on_open, titles):
        self.items.append({label: label, on_open: on_open, titles: titles if titles != nil else [label]})
        self.dirty()
    func pill(self):                     # [x, width] of the rounded strip behind the icons
        let w = len(self.items) * (ICON + 6) + 8
        return [(self.w - w) // 2, w]
    func index_at(self, px):
        let pl = self.pill()
        let i = (px - self.abs_x() - pl[0] - 4) // (ICON + 6)
        return i if i >= 0 and i < len(self.items) else -1
    func windows_of(self, it):
        return self.desktop.wins.filter(f => it.titles.contains(f.title))
    override func pick(self, px, py):
        if not self.visible or not self.contains(px, py):
            return nil
        let pl = self.pill()
        if py - self.abs_y() < 4 or px - self.abs_x() < pl[0] or px - self.abs_x() >= pl[0] + pl[1]:
            return nil                   # the empty parts of the strip belong to the desktop behind it
        return self
    override func cursor_kind(self):
        return "hand"
    override func on_mouse_down(self, px, py, button):
        let i = self.index_at(px)
        if i < 0:
            return nil
        let it = self.items[i]
        let ws = self.windows_of(it)
        if len(ws) == 0:
            it.on_open(nil)
        else:
            let top = ws[len(ws) - 1]
            if top.active and top.visible:
                self.desktop.minimize(top)
            else:
                self.desktop.activate(top)
    override func draw_self(self, c, ax, ay):
        let pl = self.pill()
        c.set_alpha(200)
        c.fill_round_rect(ax + pl[0], ay + 4, pl[1], self.h - 6, 9, THEME.panel)
        c.set_alpha(255)
        c.round_rect(ax + pl[0], ay + 4, pl[1], self.h - 6, 9, THEME.border)
        let x = ax + pl[0] + 7
        for it in self.items:
            draw_app_icon(c, it.label, x, ay + 7, ICON)
            if len(self.windows_of(it)) > 0:
                c.fill_circle(x + ICON // 2, ay + 7 + ICON + 2, 1, THEME.text)
            x += ICON + 6

# a launcher on the desktop: double click opens it
export class DesktopIcon extends gui.Widget:
    let label = ""
    let on_open = nil
    let selected = false
    override func init(self, label, x, y, on_open = nil):
        super(x, y, 52, 46)
        self.label = label
        self.on_open = on_open
        self.context = ic => [["Open", a => ic.on_open(ic)], "-", ["Hide icon", a => a.hide_icon(ic)]]
    override func cursor_kind(self):
        return "hand"
    override func on_mouse_down(self, px, py, button):
        self.selected = true
        if self.app != nil and self.app.clicks == 2 and self.on_open != nil:
            self.on_open(self)
        self.dirty()
    override func draw_self(self, c, ax, ay):
        if self.selected:
            c.set_alpha(80)
            c.fill_round_rect(ax, ay, self.w, self.h, 4, THEME.accent)
            c.set_alpha(255)
        c.fill_round_rect(ax + 14, ay + 4, 24, 22, 3, 0xf1c40f)
        c.round_rect(ax + 14, ay + 4, 24, 22, 3, THEME.border)
        let t = gui.fit_text(self.label, self.w - 2)
        c.text(ax + (self.w - gfx.text_advance(t)) // 2, ay + 31, t, 0xffffff)

# a flat gradient behind everything
export class Wallpaper extends gui.Widget:
    let top = 0x1d2b53
    let bottom = 0x2a7f9e
    override func draw_self(self, c, ax, ay):
        c.gradient_rect(ax, ay, self.w, self.h, self.top, self.bottom, 1)

# a text console: scrollback, an input line and history; runs `shell.run(line)` on Enter
export class Terminal extends gui.Widget:
    let shell = nil
    let lines = []
    let input = ""
    let history = []
    let hpos = 0
    let top_pad = 3
    let on_command = nil
    override func init(self, shell, w = 200, h = 100):
        super(0, 0, w, h)
        self.shell = shell
        self.focusable = true
        self.lines = []
        self.history = []
        self.lines.append("Sprint terminal - type help")
        self.context = t => [["Paste", a => t.on_text(a.clipboard)], ["Copy last line", a => t.copy_last(a)], "-", ["Clear", a => t.clear()]]
    func copy_last(self, app):
        let i = len(self.lines) - 1
        while i > 0 and self.lines[i] == "":
            i -= 1
        app.clipboard = self.lines[i] if i >= 0 else ""
    func clear(self):
        self.lines = []
        self.dirty()
    override func cursor_kind(self):
        return "ibeam"
    func rows(self):
        return imax(1, (self.h - 6) // 10)
    func print_line(self, s):
        for l in s.split("\n"):
            self.lines.append(l)
        self.dirty()
    func submit(self):
        let line = self.input
        self.lines.append(self.shell.prompt() .. line)
        if line != "":
            self.history.append(line)
        self.hpos = len(self.history)
        self.input = ""
        let out = self.shell.run(line)
        if self.on_command != nil:
            self.on_command(line, out)
        if out != "":
            self.print_line(out)
        self.dirty()
    override func on_text(self, s):
        for cp in s.codepoints():
            if cp >= 32:
                self.input = self.input .. str.from_codepoint(cp)
        self.dirty()
    override func on_key(self, k):
        if k == "Enter":
            self.submit()
        elif k == "Backspace" and len(self.input) > 0:
            let n = len(self.input) - 1
            while n > 0 and not self.input.is_boundary(n):
                n -= 1
            self.input = self.input.slice(0, n)
            self.dirty()
        elif k == "Up" and self.hpos > 0:
            self.hpos -= 1
            self.input = self.history[self.hpos]
            self.dirty()
        elif k == "Down" and self.hpos < len(self.history):
            self.hpos += 1
            self.input = self.history[self.hpos] if self.hpos < len(self.history) else ""
            self.dirty()
    override func draw_self(self, c, ax, ay):
        c.fill_rect(ax, ay, self.w, self.h, 0x0b0f14)
        let all = self.lines.copy()
        all.append(self.shell.prompt() .. self.input .. "_")
        let n = self.rows()
        let first = imax(0, len(all) - n)
        for i in range(first, len(all)):
            c.text(ax + 4, ay + self.top_pad + (i - first) * 10, gui.fit_text(all[i], self.w - 8), 0x7CFC98)

# the desktop: an App that manages Frames
export class Desktop extends gui.App:
    let wins = []
    let wall = nil
    let bar = nil
    let dock = nil
    let start_entries = []
    let stack_changed = false          # a window moved: a compositing desktop only has to tell the GPU
    let icon_n = 0
    override func init(self, width, height, title = ""):
        super(width, height, title)
        self.wins = []
        self.show_cursor = true
        self.wall = Wallpaper(0, 0, width, height)
        self.bar = TopBar(self, width, MB)
        self.dock = Dock(self, width, DOCK_H)
        self.dock.y = height - DOCK_H
        self.root.add(self.wall)
        self.root.add(self.bar)
        self.root.add(self.dock)
    # the screen has another size: the wallpaper, bar and dock follow, a maximised window fills the new work area, the others stay reachable
    override func resize(self, width, height):
        super.resize(width, height)
        self.wall.w = width
        self.wall.h = height
        self.bar.w = width
        self.dock.w = width
        self.dock.y = height - DOCK_H
        let a = self.work_area()
        for f in self.wins:
            if f.state == "max":
                f.x = a[0]
                f.y = a[1]
                f.w = a[2]
                f.h = a[3]
                f.pw = f.w
                f.ph = f.h
            else:
                f.x = clampi(f.x, 40 - f.w, imax(40 - f.w, a[2] - 40))
                f.y = clampi(f.y, a[1], imax(a[1], a[1] + a[3] - TB))
        self.relayout()
        self.redraw()
    func set_clock(self, s):
        self.bar.clock = s
        self.redraw()
    # the Start menu: entries as for MenuBar ([label, action(app)] or "-"); it opens above the Start button
    func set_start_menu(self, entries):
        self.start_entries = entries
    func start_open(self):
        return self.ctx != nil and self.ctx.from_start
    # (the entries may be an array, or a function returning one: the "Recent" list is made each time the menu opens)
    func open_start(self):
        if self.start_open():
            self.ctx.close()
            return nil
        let es = self.start_entries
        if type(es) == "function":
            es = es(self)
        if es == nil or len(es) == 0:
            return nil
        let h = 4
        for e in es:
            h += 5 if e == "-" else 12
        self.context_menu(0, MB, es)
        self.ctx.from_start = true
    # the menu a right click on the bare desktop opens
    func set_desktop_menu(self, entries):
        self.wall.context = entries
    # an icon taken off the desktop for this session (the Start menu still opens the program)
    func hide_icon(self, ic):
        self.root.children = self.root.children.filter(g => g != ic)
        self.redraw()
    func set_wallpaper(self, top, bottom):
        self.wall.top = top
        self.wall.bottom = bottom
        self.redraw()
    # [x, y, w, h] free for windows
    func work_area(self):
        return [0, MB, self.width, self.height - MB - DOCK_H]
    # an icon at a given place
    func add_icon(self, label, x, y, on_open = nil):
        let ic = DesktopIcon(label, x, y, on_open)
        self.root.add(ic)
        self.stack()
        return ic
    # a program in the dock (its icon is drawn by draw_app_icon from the label; `titles`: the window titles that count as this program's windows)
    func add_app(self, label, on_open = nil, titles = nil):
        self.dock.add_item(label, on_open, titles)
    func add_icon_auto(self, label, on_open = nil):
        self.add_app(label, on_open, nil)
    # keep the z-order: wallpaper, icons, frames (back to front), taskbar
    func stack(self):
        let order = [self.wall]
        for ch in self.root.children:
            if ch != self.wall and ch != self.bar and ch != self.dock and not self.wins.contains(ch):
                order.append(ch)
        for f in self.wins:
            order.append(f)
        order.append(self.bar)
        order.append(self.dock)
        self.root.children = order
        self.redraw()
    func open_window(self, title, x, y, w, h, content = nil):
        let a = self.work_area()
        w = imin(w, a[2])
        h = imin(h, a[3])
        x = imax(0, imin(x, a[2] - w))
        y = imax(0, imin(y, a[3] - h))
        let f = Frame(title, x, y, w, h, content)
        f.desktop = self
        self.root.add(f)
        self.wins.append(f)
        self.activate(f)
        return f
    func activate(self, f):
        let rest = self.wins.filter(g => g != f)
        rest.append(f)
        self.wins = rest
        for g in self.wins:
            g.active = g == f
        f.state = "max" if f.state == "max" else "normal"
        f.visible = true
        self.stack()
        self.relayout()
    func top(self):
        for i in range(len(self.wins) - 1, -1, -1):
            if self.wins[i].visible:
                return self.wins[i]
        return nil
    func minimize(self, f):
        f.visible = false
        f.state = "min" if f.state != "max" else "min"
        f.active = false
        let t = self.top()
        if t != nil:
            self.activate(t)
        self.redraw()
    func close_frame(self, f):
        if f.on_close != nil and f.on_close(f) == false:
            return nil
        self.wins = self.wins.filter(g => g != f)
        self.root.children = self.root.children.filter(g => g != f)
        let t = self.top()
        if t != nil:
            self.activate(t)
        self.relayout()
        self.redraw()
    func toggle_max(self, f):
        let a = self.work_area()
        if f.state == "max":
            f.x = f.saved[0]
            f.y = f.saved[1]
            f.w = f.saved[2]
            f.h = f.saved[3]
            f.state = "normal"
        else:
            f.saved = [f.x, f.y, f.w, f.h]
            f.x = a[0]
            f.y = a[1]
            f.w = a[2]
            f.h = a[3]
            f.state = "max"
        f.pw = f.w
        f.ph = f.h
        self.relayout()
        self.redraw()
    # the Frame that contains a widget, if any
    func frame_of(self, w):
        while w != nil and not self.wins.contains(w):
            w = w.parent
        return w
    override func dispatch(self, ev):
        if ev.type == "mouse_down" and self.modal == nil and self.ctx == nil and self.popup == nil:
            let hit = self.pick_at(ev.x, ev.y)
            let f = self.frame_of(hit)
            if f != nil and not f.active:
                self.activate(f)
            elif f == nil and hit != nil and hit != self.bar and hit != self.dock:
                for g in self.wins:
                    g.active = false
                self.redraw()
        super.dispatch(ev)
