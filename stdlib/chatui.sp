# chatui: a chat screen in the style of ChatGPT / Claude, drawn by one widget (the standard widgets make small, plain screens).
#   view = chatui.ChatView(on_send, title)      on_send(view, text) is called when the user presses Enter (Shift+Enter makes a new line) or the send button
#   view.add("user" | "assistant", text)         a message (the view scrolls to the end)
#   view.set_busy(true/false)                    shows "Thinking ..." with moving dots (call view.tick() about three times a second)
#   view.set_notice(text)                        the small line under the input box (status, errors)
#   view.clear()                                 empties the conversation (the greeting and the suggestions come back)
#   view.on_new / view.on_settings               called by the "New chat" / "Settings" buttons of the top bar
#   view.suggestions = [...]                     the buttons of the empty screen; a click sends the text
import gui
import gfx

func imin(a, b):
    return a if a < b else b
func imax(a, b):
    return a if a > b else b
func clamp(v, lo, hi):
    return lo if v < lo else (hi if v > hi else v)
func call1(f, a):
    if f != nil:
        f(a)
func call2(f, a, b):
    if f != nil:
        f(a, b)

# the input box: Enter sends, Shift+Enter makes a new line
class Composer extends gui.TextArea:
    let owner = nil
    override func on_key(self, k):
        if k == "Enter":
            self.owner.send_now()
            return nil
        super.on_key(k)

const TOP = 30
const AV = 22
const LH = 16

export class ChatView extends gui.Widget:
    let msgs = []
    let lay = []                      # per message: [lines, height, bubble width]
    let lay_w = -1
    let scroll = 0
    let busy = false
    let dots = 0
    let notice = ""
    let title = "AI Chat"
    let on_send = nil
    let on_new = nil
    let on_settings = nil
    let composer = nil
    let suggestions = []
    let chips = []                    # hit boxes [x, y, w, h, text]
    let hot = ""                      # the button under the pointer ("new", "settings", "send", chip text)
    let max_scroll = 0
    override func init(self, on_send, title = "AI Chat"):
        super(0, 0, 480, 330)
        self.on_send = on_send
        self.title = title
        self.msgs = []
        self.lay = []
        self.suggestions = []
        self.chips = []
        self.composer = Composer(0, 0, 100, 40, "")
        self.composer.owner = self
        self.add(self.composer)
        self.focusable = false

    # ---- geometry ----
    func col_w(self):
        return imin(self.w - 32, 620)
    func col_x(self):
        return (self.w - self.col_w()) // 2
    func comp_h(self):
        return 56
    func bottom_h(self):
        return self.comp_h() + 34
    override func layout(self):
        let cx = self.col_x()
        let cw = self.col_w()
        let ch = self.comp_h()
        self.composer.x = cx + 12
        self.composer.y = self.h - self.bottom_h() + 8 + 8
        self.composer.w = cw - 24 - 40
        self.composer.h = ch - 16
        self.lay_w = -1
        for c in self.children:
            c.layout()
    func send_rect(self):
        let cx = self.col_x()
        let cw = self.col_w()
        return [cx + cw - 12 - 30, self.h - self.bottom_h() + 8 + (self.comp_h() - 30) // 2, 30, 30]

    # ---- messages ----
    func add_msg(self, role, text):
        self.msgs.append({role: role, text: text})
        self.lay_w = -1
        self.to_end()
    func clear(self):
        self.msgs = []
        self.lay = []
        self.lay_w = -1
        self.scroll = 0
        self.busy = false
        self.dirty()
    func set_busy(self, b):
        self.busy = b
        self.lay_w = -1
        self.to_end()
    func set_notice(self, t):
        self.notice = t
        self.dirty()
    func tick(self):
        if self.busy:
            self.dots = (self.dots + 1) % 4
            self.dirty()
    func text_cols(self, px):
        return imax(4, px // 6)
    func rebuild(self):
        if self.lay_w == self.w and len(self.lay) == len(self.msgs) + (1 if self.busy else 0):
            return nil
        self.lay_w = self.w
        self.lay = []
        let cw = self.col_w()
        for m in self.msgs:
            if m.role == "user":
                let maxw = cw * 3 // 4 - 28
                let lines = gui.wrap_lines(m.text, self.text_cols(maxw))
                let wide = 0
                for l in lines:
                    wide = imax(wide, gfx.text_advance(l))
                self.lay.append([lines, len(lines) * LH + 16, wide + 28])
            else:
                let lines = gui.wrap_lines(m.text, self.text_cols(cw - AV - 14))
                self.lay.append([lines, imax(len(lines) * LH, AV), 0])
        if self.busy:
            self.lay.append([["Thinking"], AV, 0])
        let total = 14
        for l in self.lay:
            total += l[1] + 14
        self.max_scroll = imax(0, total - (self.h - self.bottom_h() - TOP))
    func to_end(self):
        self.rebuild()
        self.scroll = self.max_scroll
        self.dirty()

    # ---- input ----
    func send_now(self):
        let t = self.composer.text.trim()
        if t == "" or self.busy:
            return nil
        self.composer.set_text("")
        self.composer.cursor = 0
        call2(self.on_send, self, t)
    override func on_wheel(self, dy):
        self.rebuild()
        if self.max_scroll == 0:
            return false
        self.scroll = clamp(self.scroll + (36 if dy > 0 else -36), 0, self.max_scroll)
        self.dirty()
        return true
    func button_at(self, px, py):
        let ax = self.abs_x()
        let ay = self.abs_y()
        let x = px - ax
        let y = py - ay
        if y >= 0 and y < TOP:
            if x >= self.w - 70 and x < self.w - 8:
                return "settings"
            if x >= self.w - 150 and x < self.w - 74:
                return "new"
        let r = self.send_rect()
        if x >= r[0] and x < r[0] + r[2] and y >= r[1] and y < r[1] + r[3]:
            return "send"
        for c in self.chips:
            if x >= c[0] and x < c[0] + c[2] and y >= c[1] and y < c[1] + c[3]:
                return c[4]
        return ""
    override func on_mouse_down(self, px, py, button):
        let b = self.button_at(px, py)
        if b == "new":
            call1(self.on_new, self)
        elif b == "settings":
            call1(self.on_settings, self)
        elif b == "send":
            self.send_now()
        elif b != "":
            call2(self.on_send, self, b)
        if self.app != nil:
            self.app.set_focus(self.composer)
        self.dirty()
    # ---- drawing ----
    func draw_text_lines(self, c, x, y, lines, col):
        for i in range(len(lines)):
            c.text(x, y + i * LH + (LH - 8) // 2 - (2 if lines[i].char_count() != len(lines[i]) else 0), lines[i], col)
    override func draw_self(self, c, ax, ay):
        self.rebuild()
        let T = gui.THEME
        let dark = T.bg < 0x808080
        let page = 0x212121 if dark else 0xffffff
        let ink = 0xececec if dark else 0x1a1a1a
        let dim = 0x9b9b9b if dark else 0x6b6b6b
        let bubble = 0x2f2f2f if dark else 0xf0f0f0
        let line = 0x3a3a3a if dark else 0xe0e0e0
        let accent = 0xd97757
        c.fill_rect(ax, ay, self.w, self.h, page)
        # top bar
        c.fill_rect(ax, ay + TOP - 1, self.w, 1, line)
        c.text(ax + 12, ay + 11, self.title, ink)
        let nlab = "New chat"
        let slab = "Settings"
        if self.hot == "new":
            c.fill_round_rect(ax + self.w - 150, ay + 4, 76, 22, 6, bubble)
        if self.hot == "settings":
            c.fill_round_rect(ax + self.w - 70, ay + 4, 62, 22, 6, bubble)
        c.text(ax + self.w - 150 + (76 - c.text_width(nlab)) // 2, ay + 11, nlab, ink)
        c.text(ax + self.w - 70 + (62 - c.text_width(slab)) // 2, ay + 11, slab, ink)
        let cx = ax + self.col_x()
        let cw = self.col_w()
        let area_h = self.h - self.bottom_h() - TOP
        self.chips = []
        if len(self.msgs) == 0 and not self.busy:
            # the empty screen: a greeting and a few things to try
            let g = "How can I help you today?"
            c.fill_circle(ax + self.w // 2, ay + TOP + area_h // 3 - 28, 16, accent)
            c.text(ax + self.w // 2 - 3, ay + TOP + area_h // 3 - 32, "S", 0xffffff)
            c.text(ax + (self.w - gfx.text_advance(g, 2)) // 2, ay + TOP + area_h // 3, g, ink, 2)
            let y = ay + TOP + area_h // 3 + 40
            for s in self.suggestions:
                let tw = c.text_width(s) + 28
                tw = imin(tw, cw)
                let x = ax + (self.w - tw) // 2
                let hot = self.hot == s
                c.fill_round_rect(x, y, tw, 26, 13, bubble if not hot else line)
                c.round_rect(x, y, tw, 26, 13, line)
                c.text(x + 14, y + 9, s, ink)
                self.chips.append([x - ax, y - ay, tw, 26, s])
                y += 34
        else:
            c.set_clip(ax, ay + TOP, self.w, area_h)
            let y = ay + TOP + 14 - self.scroll
            for i in range(len(self.lay)):
                let l = self.lay[i]
                let role = self.msgs[i].role if i < len(self.msgs) else "assistant"
                if y + l[1] >= ay + TOP and y < ay + TOP + area_h:
                    if role == "user":
                        let bw = l[2]
                        let bx = cx + cw - bw
                        c.fill_round_rect(bx, y, bw, l[1], 14, bubble)
                        self.draw_text_lines(c, bx + 14, y + 8, l[0], ink)
                    else:
                        c.fill_circle(cx + AV // 2, y + AV // 2, AV // 2, accent)
                        c.text(cx + AV // 2 - 3, y + AV // 2 - 4, "S", 0xffffff)
                        if i < len(self.msgs):
                            self.draw_text_lines(c, cx + AV + 12, y + (AV - LH) // 2 + 1, l[0], ink)
                        else:
                            c.text(cx + AV + 12, y + AV // 2 - 4, "Thinking" .. ".".repeat(self.dots), dim)
                y += l[1] + 14
            c.clear_clip()
            if self.max_scroll > 0:
                let th = imax(24, area_h * area_h // (area_h + self.max_scroll))
                let ty = ay + TOP + (area_h - th) * self.scroll // self.max_scroll
                c.fill_round_rect(ax + self.w - 8, ty, 4, th, 2, line)
        # the input box
        let by = ay + self.h - self.bottom_h() + 8
        c.fill_round_rect(cx, by, cw, self.comp_h(), 18, bubble)
        c.round_rect(cx, by, cw, self.comp_h(), 18, line)
        let r = self.send_rect()
        let has = self.composer.text.trim() != "" and not self.busy
        c.fill_circle(ax + r[0] + 15, ay + r[1] + 15, 15, (accent if self.hot != "send" else 0xe58a6c) if has else line)
        c.line(ax + r[0] + 15, ay + r[1] + 22, ax + r[0] + 15, ay + r[1] + 9, 0xffffff)
        c.line(ax + r[0] + 9, ay + r[1] + 15, ax + r[0] + 15, ay + r[1] + 9, 0xffffff)
        c.line(ax + r[0] + 21, ay + r[1] + 15, ax + r[0] + 15, ay + r[1] + 9, 0xffffff)
        c.text(cx, ay + self.h - 22, self.notice, dim)
