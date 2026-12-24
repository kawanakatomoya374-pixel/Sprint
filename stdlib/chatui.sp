# chatui: a chat screen in the style of ChatGPT / Claude, drawn by one widget (the standard widgets make small, plain screens).
#   view = chatui.ChatView(on_send, title)      on_send(view, text) is called when the user presses Enter (Shift+Enter makes a new line) or the send button
#   view.add("user" | "assistant", text)         a message (the view scrolls to the end)
#   view.set_busy(true/false)                    shows "Thinking ..." with moving dots (call view.tick() about three times a second)
#   view.set_notice(text)                        the small line under the input box (status, errors)
#   view.clear()                                 empties the conversation (the greeting and the suggestions come back)
#   view.on_new / view.on_settings               called by the "New chat" / "Settings" buttons of the top bar
#   view.model_items = [[key, label, note, ready]]; view.model_key; view.on_model(view, key)   the model menu (click the name in the top bar): a list and two sliders
#   view.ctx_labels / view.ctx_index / view.on_ctx(view, i)      the Context slider;  view.think_labels / view.think_index / view.think_enabled / view.on_think(view, i)   the Thinking slider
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

# colour helpers: a blend of two 0xRRGGBB colours, and a vertical gradient
func mix(a, b, t, n):
    if n <= 0:
        return a
    let r = ((a >> 16) & 255) + ((((b >> 16) & 255) - ((a >> 16) & 255)) * t) // n
    let g = ((a >> 8) & 255) + ((((b >> 8) & 255) - ((a >> 8) & 255)) * t) // n
    let bl = (a & 255) + (((b & 255) - (a & 255)) * t) // n
    return (r << 16) | (g << 8) | bl
func vgrad(c, x, y, w, h, a, b):
    for i in range(h):
        c.fill_rect(x, y + i, w, 1, mix(a, b, i, h - 1))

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
    let live_head = ""
    let live_body = ""
    let notice = ""
    let title = "AI Chat"
    let on_send = nil
    let on_new = nil
    let on_settings = nil
    let on_memory = nil              # the "Memory" button (the 256-character note the assistant always sees)
    let on_history = nil             # the "History" button (earlier conversations)
    let composer = nil
    let suggestions = []
    let chips = []                    # hit boxes [x, y, w, h, text]
    let hot = ""                      # the button under the pointer ("new", "settings", "send", chip text)
    let max_scroll = 0
    let menu = false                  # the model menu is open
    let model_items = []
    let model_key = ""
    let on_model = nil
    let ctx_labels = []
    let ctx_index = 0
    let on_ctx = nil
    let think_labels = []
    let think_index = 0
    let think_enabled = true
    let on_think = nil
    let menu_scroll = 0
    let grab = ""                     # the slider being dragged ("ctx" or "think")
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


    # ---- the model menu ----
    func menu_rect(self):
        let rows = imin(len(self.model_items), 6)
        let h = 30 + rows * 28 + 8 + 2 * 44 + 8
        return [10, TOP + 2, imin(self.w - 20, 330), h]
    func slider_track(self, i):        # i = 0 context, 1 thinking: [x, y, w] of the track
        let r = self.menu_rect()
        let rows = imin(len(self.model_items), 6)
        return [r[0] + 16, r[1] + 30 + rows * 28 + 8 + i * 44 + 30, r[2] - 32]
    func slider_value(self, i, x):
        let t = self.slider_track(i)
        let n = len(self.ctx_labels) if i == 0 else len(self.think_labels)
        if n < 2:
            return 0
        return clamp((x - t[0] + (t[2] // (n - 1)) // 2) * (n - 1) // t[2], 0, n - 1)
    func menu_hit(self, x, y):         # [what, index]: "model", "ctx", "think", "inside", "" (outside)
        let r = self.menu_rect()
        if x < r[0] or x >= r[0] + r[2] or y < r[1] or y >= r[1] + r[3]:
            return ["", 0]
        let rows = imin(len(self.model_items), 6)
        if y >= r[1] + 30 and y < r[1] + 30 + rows * 28:
            return ["model", self.menu_scroll + (y - r[1] - 30) // 28]
        for i in range(2):
            let t = self.slider_track(i)
            if y >= t[1] - 14 and y < t[1] + 14:
                return ["ctx" if i == 0 else "think", 0]
        return ["inside", 0]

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
    # what the model has written so far (its thoughts): shown under "Thinking ..." while the answer is not there yet
    func set_live(self, head, body):
        if head == self.live_head and body == self.live_body:
            return nil
        self.live_head = head
        self.live_body = body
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
            let tl = gui.wrap_lines(self.live_body, self.text_cols(cw - AV - 14)) if self.live_body != "" else []
            if len(tl) > 8:
                tl = tl.slice(len(tl) - 8, len(tl))
            self.lay.append([["Thinking"], AV + (len(tl) * LH + 8 if len(tl) > 0 else 0), 0, tl])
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
        if self.menu:
            self.menu_scroll = clamp(self.menu_scroll + (1 if dy > 0 else -1), 0, imax(0, len(self.model_items) - 6))
            self.dirty()
            return true
        self.rebuild()
        if self.max_scroll == 0:
            return false
        self.scroll = clamp(self.scroll + (36 if dy > 0 else -36), 0, self.max_scroll)
        self.dirty()
        return true
    func set_slider(self, which, lx):
        if which == "ctx":
            let v = self.slider_value(0, lx)
            if v != self.ctx_index:
                self.ctx_index = v
                call2(self.on_ctx, self, v)
        elif which == "think":
            let v = self.slider_value(1, lx)
            if v != self.think_index:
                self.think_index = v
                call2(self.on_think, self, v)
        self.dirty()
    override func on_drag(self, px, py):
        if self.grab != "":
            self.set_slider(self.grab, px - self.abs_x())
    override func on_mouse_up(self, px, py, button, inside):
        self.grab = ""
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
            if x >= self.w - 210 and x < self.w - 154:
                return "memory"
            if x >= self.w - 270 and x < self.w - 214:
                return "history"
        let r = self.send_rect()
        if x >= r[0] and x < r[0] + r[2] and y >= r[1] and y < r[1] + r[3]:
            return "send"
        for c in self.chips:
            if x >= c[0] and x < c[0] + c[2] and y >= c[1] and y < c[1] + c[3]:
                return c[4]
        return ""
    override func on_mouse_down(self, px, py, button):
        let lx = px - self.abs_x()
        let ly = py - self.abs_y()
        if self.menu:
            let h = self.menu_hit(lx, ly)
            if h[0] == "model":
                if h[1] < len(self.model_items):
                    self.menu = false
                    call2(self.on_model, self, self.model_items[h[1]][0])
            elif h[0] == "ctx" or h[0] == "think":
                if h[0] == "ctx" or self.think_enabled:
                    self.grab = h[0]
                    self.set_slider(h[0], lx)
            elif h[0] == "":
                self.menu = false
            self.dirty()
            return nil
        if ly >= 0 and ly < TOP and lx < self.w - 280:
            self.menu = true
            self.dirty()
            return nil
        let b = self.button_at(px, py)
        if b == "new":
            call1(self.on_new, self)
        elif b == "settings":
            call1(self.on_settings, self)
        elif b == "memory":
            call1(self.on_memory, self)
        elif b == "history":
            call1(self.on_history, self)
        elif b == "send":
            self.send_now()
        elif b != "":
            call2(self.on_send, self, b)
        if self.app != nil:
            self.app.set_focus(self.composer)
        self.dirty()
    func draw_menu(self, c, ax, ay, ink, dim, bubble, line, accent):
        let r = self.menu_rect()
        let x0 = ax + r[0]
        let y0 = ay + r[1]
        c.set_alpha(90)
        c.fill_round_rect(x0 + 3, y0 + 4, r[2], r[3], 12, 0x000000)
        c.set_alpha(255)
        c.fill_round_rect(x0, y0, r[2], r[3], 12, 0x2b2b2b if bubble < 0x808080 else 0xffffff)
        c.round_rect(x0, y0, r[2], r[3], 12, line)
        c.text(x0 + 16, y0 + 12, "Model", dim)
        let rows = imin(len(self.model_items), 6)
        for i in range(rows):
            let k = self.menu_scroll + i
            if k >= len(self.model_items):
                break
            let m = self.model_items[k]
            let y = y0 + 30 + i * 28
            if m[0] == self.model_key:
                c.fill_round_rect(x0 + 6, y, r[2] - 12, 26, 8, line)
            c.text(x0 + 16, y + 4, m[1], ink if m[3] else dim)
            c.text(x0 + 16, y + 15, m[2], dim)
            if m[0] == self.model_key:
                c.text(x0 + r[2] - 24, y + 9, "*", accent)
        if len(self.model_items) > rows:
            c.text(x0 + r[2] - 70, y0 + 12, "scroll for more", dim)
        for i in range(2):
            let t = self.slider_track(i)
            let labels = self.ctx_labels if i == 0 else self.think_labels
            let idx = self.ctx_index if i == 0 else self.think_index
            let on = i == 0 or self.think_enabled
            c.text(x0 + 16, ay + t[1] - 24, "Context" if i == 0 else "Thinking", ink if on else dim)
            if len(labels) > 0:
                let lab = labels[idx] if on else "not for this model"
                c.text(x0 + r[2] - 16 - c.text_width(lab), ay + t[1] - 24, lab, accent if on else dim)
            c.fill_round_rect(ax + t[0], ay + t[1] - 2, t[2], 4, 2, line)
            let n = len(labels)
            if n >= 2 and on:
                for k in range(n):
                    c.fill_circle(ax + t[0] + t[2] * k // (n - 1), ay + t[1], 2, dim)
                let hx = ax + t[0] + t[2] * idx // (n - 1)
                c.fill_circle(hx, ay + t[1], 7, accent)
                c.fill_circle(hx, ay + t[1], 3, 0xffffff)

    # ---- drawing ----
    # an assistant message: ``` blocks in a dark box, # headings in the accent colour, - bullets
    func draw_md_lines(self, c, x, y, lines, col, accent, wpx):
        let code = false
        for i in range(len(lines)):
            let ln = lines[i]
            let ty = y + i * LH + (LH - 8) // 2 - (2 if ln.char_count() != len(ln) else 0)
            if ln.starts_with("```"):
                code = not code
                c.fill_round_rect(x - 6, y + i * LH + 1, wpx, LH - 2, 4, 0x15191f)
                c.text(x, ty, ln.slice(3, len(ln)) if len(ln) > 3 else "code", 0x6c7a89)
            elif code:
                c.fill_rect(x - 6, y + i * LH, wpx, LH, 0x15191f)
                c.text(x, ty, ln, 0xa9dc9c)
            elif ln.starts_with("# ") or ln.starts_with("## ") or ln.starts_with("### "):
                let h = ln.slice(ln.find(" ") + 1, len(ln))
                c.text(x, ty, h, accent)
                c.text(x + 1, ty, h, accent)
            elif ln.starts_with("- ") or ln.starts_with("* "):
                c.fill_circle(x + 4, y + i * LH + LH // 2, 2, accent)
                c.text(x + 14, ty, ln.slice(2, len(ln)), col)
            else:
                c.text(x, ty, ln, col)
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
        vgrad(c, ax, ay, self.w, TOP - 1, mix(page, accent, 1, 10), page)
        c.fill_rect(ax, ay + TOP - 1, self.w, 1, mix(line, accent, 1, 2))
        let tw = c.text_width(self.title) + 34
        if self.menu:
            c.fill_round_rect(ax + 6, ay + 4, tw, 22, 6, bubble)
        c.text(ax + 12, ay + 11, self.title, ink)
        c.text(ax + 13, ay + 11, self.title, ink)
        c.text(ax + 12 + tw - 28, ay + 11, "v", dim)
        let nlab = "New chat"
        let slab = "Settings"
        if self.hot == "new":
            c.fill_round_rect(ax + self.w - 150, ay + 4, 76, 22, 6, bubble)
        if self.hot == "settings":
            c.fill_round_rect(ax + self.w - 70, ay + 4, 62, 22, 6, bubble)
        if self.hot == "memory":
            c.fill_round_rect(ax + self.w - 210, ay + 4, 56, 22, 6, bubble)
        if self.hot == "history":
            c.fill_round_rect(ax + self.w - 270, ay + 4, 56, 22, 6, bubble)
        c.text(ax + self.w - 210 + (56 - c.text_width("Memory")) // 2, ay + 11, "Memory", ink)
        c.text(ax + self.w - 270 + (56 - c.text_width("History")) // 2, ay + 11, "History", ink)
        c.text(ax + self.w - 150 + (76 - c.text_width(nlab)) // 2, ay + 11, nlab, ink)
        c.text(ax + self.w - 70 + (62 - c.text_width(slab)) // 2, ay + 11, slab, ink)
        let cx = ax + self.col_x()
        let cw = self.col_w()
        let area_h = self.h - self.bottom_h() - TOP
        self.chips = []
        if len(self.msgs) == 0 and not self.busy:
            # the empty screen: a greeting and a few things to try
            let g = "How can I help you today?"
            let lx = ax + self.w // 2
            let ly = ay + TOP + area_h // 3 - 34
            c.fill_circle(lx, ly, 30, mix(page, accent, 1, 6))
            c.fill_circle(lx, ly, 23, mix(page, accent, 1, 3))
            c.fill_circle(lx, ly, 16, accent)
            c.text(lx - 3, ly - 4, "S", 0xffffff)
            c.text(lx - 2, ly - 4, "S", 0xffffff)
            c.text(ax + (self.w - gfx.text_advance(g, 2)) // 2, ay + TOP + area_h // 3, g, ink, 2)
            let y = ay + TOP + area_h // 3 + 40
            for s in self.suggestions:
                let tw = c.text_width(s) + 38
                tw = imin(tw, cw)
                let x = ax + (self.w - tw) // 2
                let hot = self.hot == s
                c.fill_round_rect(x + 1, y + 2, tw, 26, 13, mix(page, 0x000000, 1, 4))
                c.fill_round_rect(x, y, tw, 26, 13, bubble if not hot else mix(bubble, accent, 1, 4))
                c.round_rect(x, y, tw, 26, 13, mix(line, accent, 1, 3) if hot else line)
                c.fill_circle(x + 12, y + 13, 3, accent)
                c.text(x + 22, y + 9, s, ink)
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
                        c.fill_round_rect(bx + 1, y + 2, bw, l[1], 14, mix(page, 0x000000, 1, 3))
                        c.fill_round_rect(bx, y, bw, l[1], 14, mix(0x9a4f38, accent, 1, 4) if dark else accent)
                        self.draw_text_lines(c, bx + 14, y + 8, l[0], 0xffffff)
                    else:
                        c.fill_circle(cx + AV // 2, y + AV // 2 + 1, AV // 2 + 2, mix(page, accent, 1, 3))
                        c.fill_circle(cx + AV // 2, y + AV // 2 + 1, AV // 2, accent)
                        c.text(cx + AV // 2 - 3, y + AV // 2 - 3, "S", 0xffffff)
                        let card = mix(page, 0xffffff, 1, 28) if dark else mix(page, 0x000000, 1, 24)
                        if i < len(self.msgs):
                            c.fill_round_rect(cx + AV + 6, y - 6, cw - AV - 6, l[1] + 12, 12, card)
                            c.fill_rect(cx + AV + 6, y - 2, 3, l[1] + 4, accent)
                            self.draw_md_lines(c, cx + AV + 16, y + (AV - LH) // 2 + 1 if len(l[0]) == 1 else y, l[0], ink, accent, cw - AV - 24)
                        else:
                            c.fill_round_rect(cx + AV + 6, y - 6, cw - AV - 6, l[1] + 12, 12, card)
                            for d in range(3):
                                let on = d == self.dots % 3
                                c.fill_circle(cx + AV + 20 + d * 12, y + AV // 2, 4 if on else 3, accent if on else dim)
                            c.text(cx + AV + 62, y + AV // 2 - 4, "Thinking" .. (" " .. self.live_head if self.live_head != "" else ""), dim)
                            if len(l) > 3 and len(l[3]) > 0:
                                c.fill_rect(cx + AV + 16, y + AV + 4, 2, len(l[3]) * LH + 4, mix(dim, accent, 1, 2))
                                self.draw_text_lines(c, cx + AV + 26, y + AV + 6, l[3], dim)
                y += l[1] + 14
            c.clear_clip()
            if self.max_scroll > 0:
                let th = imax(24, area_h * area_h // (area_h + self.max_scroll))
                let ty = ay + TOP + (area_h - th) * self.scroll // self.max_scroll
                c.fill_round_rect(ax + self.w - 8, ty, 4, th, 2, line)
        # the input box
        let by = ay + self.h - self.bottom_h() + 8
        c.fill_round_rect(cx + 1, by + 2, cw, self.comp_h(), 18, mix(page, 0x000000, 1, 3))
        c.fill_round_rect(cx, by, cw, self.comp_h(), 18, bubble)
        c.round_rect(cx, by, cw, self.comp_h(), 18, mix(line, accent, 1, 2) if self.composer.text.trim() != "" else line)
        let r = self.send_rect()
        let has = self.composer.text.trim() != "" and not self.busy
        c.fill_circle(ax + r[0] + 15, ay + r[1] + 15, 15, (accent if self.hot != "send" else 0xe58a6c) if has else line)
        c.line(ax + r[0] + 15, ay + r[1] + 22, ax + r[0] + 15, ay + r[1] + 9, 0xffffff)
        c.line(ax + r[0] + 9, ay + r[1] + 15, ax + r[0] + 15, ay + r[1] + 9, 0xffffff)
        c.line(ax + r[0] + 21, ay + r[1] + 15, ax + r[0] + 15, ay + r[1] + 9, 0xffffff)
        c.text(cx, ay + self.h - 22, self.notice, dim)
        if self.menu:
            self.draw_menu(c, ax, ay, ink, dim, bubble, line, accent)
