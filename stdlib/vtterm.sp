# vtterm: the Terminal window's widget for a Linux program on a pseudo terminal. It owns a `vt` emulator (src/lib/lib_vt.c): bytes the program wrote go in through feed(),
# the grid is drawn here (cells are 6 x 10 pixels, a wide character takes two), and what is typed comes out through the `send` callback as the bytes a terminal sends
# (arrows as escape sequences, Ctrl+letter as control codes, Alt as an ESC prefix ...). The window size gives the number of columns and rows: when it changes the
# emulator is resized and `on_resize(cols, rows)` tells the program (SIGWINCH).
import gui
import gfx
import str
import vt

const CELL_W = 6
const CELL_H = 10
const PAD = 3
const DEFAULT_FG = 0xe6e8ee
const DEFAULT_BG = 0x0b0f14
const SCROLLBACK = 2000

func imax(a, b):
    return a if a > b else b

func imin(a, b):
    return a if a < b else b

# the modifier number xterm puts in a sequence: 1 + shift 1 + alt 2 + ctrl 4
func mod_number(shift, alt, ctrl):
    return 1 + (1 if shift else 0) + (2 if alt else 0) + (4 if ctrl else 0)

const ARROWS = {Up: "A", Down: "B", Right: "C", Left: "D"}
const TILDES = {Insert: "2", Delete: "3", PageUp: "5", PageDown: "6", F5: "15", F6: "17", F7: "18", F8: "19", F9: "20", F10: "21", F11: "23", F12: "24"}
const SS3 = {F1: "P", F2: "Q", F3: "R", F4: "S"}

# the bytes (as a string) a key sends to the program, or nil for a key that sends nothing. `k` is a key name from inputd ("Up", "Ctrl+c", "Alt+x", "Shift+Tab", "Enter" ...);
# appcur = the program asked for application cursor keys (ESC O A instead of ESC [ A)
export func key_bytes(k, appcur = false):
    let ctrl = false
    let alt = false
    let shift = false
    let base = k
    let more = true
    while more:
        more = false
        if base.starts_with("Ctrl+") and len(base) > 5:
            ctrl = true
            base = base.slice(5, len(base))
            more = true
        elif base.starts_with("Alt+") and len(base) > 4:
            alt = true
            base = base.slice(4, len(base))
            more = true
        elif base.starts_with("Shift+") and len(base) > 6:
            shift = true
            base = base.slice(6, len(base))
            more = true
    let m = mod_number(shift, alt, ctrl)
    if base in ARROWS:
        if m > 1:
            return "\x1b[1;" .. to_string(m) .. ARROWS[base]
        return ("\x1bO" if appcur else "\x1b[") .. ARROWS[base]
    if base == "Home" or base == "End":
        let f = "H" if base == "Home" else "F"
        if m > 1:
            return "\x1b[1;" .. to_string(m) .. f
        return ("\x1bO" if appcur else "\x1b[") .. f
    if base in TILDES:
        return "\x1b[" .. TILDES[base] .. (";" .. to_string(m) if m > 1 else "") .. "~"
    if base in SS3:
        if m > 1:
            return "\x1b[1;" .. to_string(m) .. SS3[base]
        return "\x1bO" .. SS3[base]
    if base == "Enter":
        return "\x1b\r" if alt else "\r"
    if base == "Backspace":
        return "\x1b\x7f" if alt else "\x7f"
    if base == "Tab":
        return "\x1b[Z" if shift else "\t"
    if base == "Escape":
        return "\x1b"
    if base == "Space":
        if ctrl:
            return "\x00"
        return "\x1b " if alt else nil            # a plain Space also arrives as a text event: only Alt / Ctrl matter here
    # a single character with Ctrl and / or Alt
    if (ctrl or alt) and base.char_count() == 1:
        let cp = 0
        for x in base.codepoints():
            cp = x
            break
        let out = base
        if ctrl:
            if cp >= 97 and cp <= 122:
                out = str.from_codepoint(cp - 96)
            elif cp >= 65 and cp <= 90:
                out = str.from_codepoint(cp - 64)
            elif cp == 91:
                out = "\x1b"
            elif cp == 92:
                out = "\x1c"
            elif cp == 93:
                out = "\x1d"
            elif cp == 94 or cp == 54:
                out = "\x1e"
            elif cp == 95 or cp == 45:
                out = "\x1f"
            else:
                return nil
        return ("\x1b" .. out) if alt else out
    return nil

export class PtyTerminal extends gui.Widget:
    let id = -1
    let cols = 80
    let rows = 24
    let back = 0                       # lines scrolled back into the history
    let send = nil                     # function(bytes) the typed bytes go to (a string or typed.u8)
    let on_resize = nil                # function(cols, rows)
    let finished = false
    override func init(self, w, h, send, on_resize):
        super(0, 0, w, h)
        self.send = send
        self.on_resize = on_resize
        self.cols = imax(2, (w - 2 * PAD) // CELL_W)
        self.rows = imax(1, (h - 2 * PAD) // CELL_H)
        self.id = vt.new(self.cols, self.rows, SCROLLBACK)
        self.focusable = true
        self.context = t => [["Paste", a => t.paste(a)], "-", ["Clear scrollback position", a => t.to_bottom()]]
    func close(self):
        if self.id >= 0:
            vt.free(self.id)
            self.id = -1
    func to_bottom(self):
        self.back = 0
        self.dirty()
    # bytes the program wrote
    func feed(self, bytes):
        if self.id < 0:
            return nil
        let reply = vt.feed(self.id, bytes)
        if len(reply) > 0 and self.send != nil:
            self.send(reply)
        self.dirty()
    func title(self):
        return vt.title(self.id) if self.id >= 0 else ""
    func emit(self, text):
        if self.send != nil and not self.finished:
            self.send(text)
    func paste(self, app):
        if app.clipboard == "":
            return nil
        if vt.modes(self.id)[1] == 1:
            self.emit("\x1b[200~" .. app.clipboard .. "\x1b[201~")
        else:
            self.emit(app.clipboard)
    override func cursor_kind(self):
        return "ibeam"
    override func layout(self):
        let c = imax(2, (self.w - 2 * PAD) // CELL_W)
        let r = imax(1, (self.h - 2 * PAD) // CELL_H)
        if self.id >= 0 and (c != self.cols or r != self.rows):
            self.cols = c
            self.rows = r
            vt.resize(self.id, c, r)
            self.back = imin(self.back, vt.scrollback(self.id))
            if self.on_resize != nil:
                self.on_resize(c, r)
    override func on_text(self, s):
        self.back = 0
        self.emit(s)
        self.dirty()
    override func on_key(self, k):
        let sb = vt.scrollback(self.id)
        if k == "Shift+PageUp":
            self.back = imin(sb, self.back + self.rows - 1)
            self.dirty()
            return nil
        if k == "Shift+PageDown":
            self.back = imax(0, self.back - (self.rows - 1))
            self.dirty()
            return nil
        if k == "Ctrl+Shift+v" or k == "Ctrl+Shift+V":
            if self.app != nil:
                self.paste(self.app)
            return nil
        let b = key_bytes(k, vt.modes(self.id)[0] == 1)
        if b != nil:
            self.back = 0
            self.emit(b)
            self.dirty()
    override func on_wheel(self, dy):
        let sb = vt.scrollback(self.id)
        self.back = imax(0, imin(sb, self.back + (3 if dy < 0 else -3)))
        self.dirty()
    override func draw_self(self, c, ax, ay):
        c.fill_rect(ax, ay, self.w, self.h, DEFAULT_BG)
        if self.id < 0:
            return nil
        for r in range(self.rows):
            for run in vt.row(self.id, r, self.back):
                let text = run[0]
                let x = ax + PAD + run[1] * CELL_W
                let y = ay + PAD + r * CELL_H
                let flags = run[5]
                let fg = run[3]
                let bg = run[4]
                if (flags & 32) != 0:                     # inverse: swap the colours (the default ones too)
                    let t = fg
                    fg = DEFAULT_BG if bg == -1 else bg
                    bg = DEFAULT_FG if t == -1 else t
                elif fg == -1:
                    fg = DEFAULT_FG
                if bg != -1:
                    c.fill_rect(x, y, run[2] * CELL_W, CELL_H, bg)
                if (flags & 2) != 0:
                    fg = (fg >> 1) & 0x7f7f7f              # faint: half the brightness
                c.text(x, y, text, fg)
                if (flags & 1) != 0:
                    c.text(x + 1, y, text, fg)             # bold: struck twice, one pixel apart
                if (flags & 8) != 0:
                    c.fill_rect(x, y + CELL_H - 2, run[2] * CELL_W, 1, fg)
                if (flags & 128) != 0:
                    c.fill_rect(x, y + CELL_H // 2, run[2] * CELL_W, 1, fg)
        let cur = vt.cursor(self.id)
        if cur[2] == 1 and self.back == 0:
            let focused = self.app != nil and self.app.focus == self
            if focused:
                c.set_alpha(170)
                c.fill_rect(ax + PAD + cur[0] * CELL_W, ay + PAD + cur[1] * CELL_H, CELL_W, CELL_H, DEFAULT_FG)
                c.set_alpha(255)
            else:
                c.rect(ax + PAD + cur[0] * CELL_W, ay + PAD + cur[1] * CELL_H, CELL_W, CELL_H, DEFAULT_FG)
