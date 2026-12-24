import gui
import gfx
import window
# separate damage rectangles, viewport culling, the clock's quiet subtrees and the sleep between ticks
let seed = 7
func rnd(n):
    seed = (seed * 1103515245 + 12345) & 0x7fffffff
    return (seed >> 8) % n
class Blinker extends gui.Widget:
    let n = 0
    override func init(self):
        super(0, 0, 20, 10)
    override func on_tick(self, ms):
        self.n += 1
        self.dirty()
    override func draw_self(self, c, ax, ay):
        c.fill_rect(ax, ay, self.w, self.h, 0xff0000 if self.n % 2 == 0 else 0x00ff00)
class Loud extends Blinker:
    override func on_tick(self, ms):
        super.on_tick(ms)
func build():
    let app = gui.App(360, 260)
    let kids = []
    for i in range(60):
        kids.append(gui.row([gui.label("row " .. i), gui.button("Go " .. i), gui.checkbox("opt", i % 2 == 0), gui.slider(0, 100, i)], 4, 2))
    let flow = gui.Flow([gui.button("flow" .. i) for i in range(9)])
    let inner = gui.scroll(gui.column([gui.label("inner " .. i) for i in range(20)], 1, 2), 100, 60)
    app.fill(gui.row([gui.scroll(gui.column(kids + [inner], 2, 4), 200, 240), gui.column([gui.button("A"), flow, gui.input("text"), inner_list()])], 6, 6))
    return app
func inner_list():
    return gui.listbox(["one", "two", "three", "four", "five", "six", "seven"])
let app = build()
app.draw()
let bad = 0
let small = 0
let parts = 0
for i in range(400):
    let k = rnd(8)
    let x = rnd(360)
    let y = rnd(260)
    if k < 4:
        app.hover_at(x, y)
        app.hover_at(rnd(360), rnd(260))
    elif k == 4:
        app.click(x, y)
    elif k == 5:
        app.scroll(x, y, 1 if rnd(3) > 0 else -1)
    elif k == 6:
        app.drag(x, y, rnd(360), rnd(260))
    else:
        app.press(["Tab", "Down", "Up", "End", "Space", "Home"][rnd(6)])
    if not app.needs_draw:
        continue
    let before = gfx.canvas(360, 260)
    before.blit(app.canvas, 0, 0)
    let c = app.draw()
    let rs = app.last_rects
    if rs != nil:
        parts += 1
        let area = 0
        # nothing outside the reported rectangles has changed
        for r in rs:
            area += (r[2] - r[0]) * (r[3] - r[1])
            before.blit_part(c, r[0], r[1], r[2] - r[0], r[3] - r[1], r[0], r[1])
        if before.diff(c) != 0:
            bad += 1
        if area * 4 < 360 * 260:
            small += 1
    let got = gfx.canvas(360, 260)
    got.blit(c, 0, 0)
    app.redraw()
    if got.diff(app.draw()) != 0:
        bad += 1
print("different", bad, "partial", parts > 100, "small", small > 50)

# ticks reach every widget that wants them, also those added after the tree went quiet
print("wake", app.next_wake())
app.advance(16)
print("wake", app.next_wake())
let bl = Blinker()
let loud = Loud()
let col = gui.column([gui.label("x")])
app.add(col)
app.advance(16)
print("quiet", app.root.quiet, app.next_wake())
col.add(bl)
app.advance(16)
app.advance(16)
col.add(loud)
app.advance(16)
print("ticks", bl.n, loud.n, app.root.quiet, app.next_wake())
let ap2 = gui.App(50, 50)
ap2.advance(10)
print(ap2.next_wake())
ap2.after(120, a => a.quit())
ap2.every(500, a => nil)
print(ap2.next_wake())
ap2.advance(100)
print(ap2.next_wake())
ap2.toast("hi")
print(ap2.next_wake())

# a backend of one's own keeps working with present() alone
class Count extends window.Headless:
    let n = 0
    override func present(self, canvas):
        self.n += 1
        super.present(canvas)
window.register("count", () => Count())
let w = window.open(360, 260, "t", "count")
let ap3 = build()
w.feed(gui.mouse_move(30, 30)).feed(gui.mouse_down(30, 30)).feed(gui.mouse_up(30, 30))
print(window.run(ap3, w), w.n)
