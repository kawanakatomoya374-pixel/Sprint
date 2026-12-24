import love
import gfx
# the love module without a window: every frame advances 1/60 s, input comes from a script
let g = love.graphics
let log = []
func note(...v):
    log.append([to_string(x) for x in v].join(" "))
func r3(a):
    return [to_int(v * 1000 + (0.5 if v >= 0 else -0.5)) for v in a]
let img = nil
let batch = nil
let ps = nil
let mesh = nil
let text = nil
let quad = nil
let t = 0.0

func load(args):
    note("args", args, g.getDimensions())
    let d = love.image.newImageData(8, 8)
    d.mapPixel((x, y, r, gg, b, a) => [x / 7.0, y / 7.0, 0.5, 1.0 if (x + y) % 3 != 0 else 0.25])
    note("pixel", r3(d.getPixel(7, 0)), d.getDimensions(), d.type())
    img = g.newImage(d)
    img.setFilter("nearest")
    note(img.getDimensions(), img.getFilter(), img.typeOf("Drawable"), img.type())
    quad = g.newQuad(2, 2, 4, 4, img)
    note(quad.getViewport())
    batch = g.newSpriteBatch(img, 100)
    for i in range(12):
        batch.setColor(1, i / 12.0, 1)
        batch.add(quad, i * 6, 0, i * 0.2, 1.5)
    batch.set(1, quad, 0, 4)
    note("batch", batch.getCount())
    ps = g.newParticleSystem(img, 64)
    ps.setParticleLifetime(0.2, 0.5)
    ps.setEmissionRate(120)
    ps.setSpeed(20, 60)
    ps.setSpread(6.28)
    ps.setSizes(1, 0.2)
    ps.setColors(1, 1, 0, 1, 1, 0, 0, 0)
    ps.setLinearAcceleration(0, 40, 0, 40)
    ps.setSpin(1, 3)
    ps.setPosition(200, 150)
    mesh = g.newMesh([[0, 0, 0, 0, 1, 0, 0], [40, 0, 1, 0, 0, 1, 0], [40, 30, 1, 1, 0, 0, 1], [0, 30, 0, 1, 1, 1, 1, 0.5]], "fan")
    text = g.newText(g.getFont(), "static\ntext")
    note(text.getDimensions(), g.getFont().getHeight(), g.getFont().getWidth("Hello"), g.getFont().getWrap("one two three four five", 60))

func update(dt):
    t += dt
    ps.update(dt)

func draw():
    g.setBackgroundColor(0.1, 0.1, 0.2)
    g.setColor(1, 1, 1)
    g.draw(img, 10, 10)
    g.draw(img, 40, 20, t * 3, 2, 3, 4, 4)
    g.draw(img, quad, 70, 10, 0, 4)
    g.draw(img, 110, 10, 0, 2, 2, 0, 0, 0.5, 0)
    g.draw(batch, 10, 50)
    g.draw(ps)
    g.draw(mesh, 150, 20)
    g.draw(text, 200, 20)
    g.setColor(0.2, 0.9, 0.4, 0.8)
    g.rectangle("fill", 10, 80, 30, 20)
    g.rectangle("line", 50, 80, 30, 20)
    g.rectangle("fill", 90, 80, 30, 20, 6)
    g.circle("line", 140, 90, 10)
    g.ellipse("fill", 170, 90, 14, 8)
    g.arc("fill", 200, 90, 12, 0, 2)
    g.arc("line", "open", 230, 90, 12, 0, 4)
    g.setLineWidth(4)
    g.line(10, 120, 40, 110, 70, 125)
    g.setLineJoin("bevel")
    g.line(80, 120, 110, 110, 140, 125)
    g.setLineStyle("rough")
    g.polygon("line", 150, 110, 170, 110, 160, 125)
    g.polygon("fill", [180, 110, 200, 110, 190, 125])
    g.setPointSize(3)
    g.points(210, 115, 220, 118, 230, 121)
    g.setLineStyle("smooth")
    g.setLineJoin("miter")
    g.setLineWidth(1)
    g.push("all")
    g.translate(60, 170)
    g.rotate(0.4)
    g.scale(1.5, 1)
    g.setColor(1, 0.6, 0.2)
    g.print("turned", 0, 0)
    g.setScissor(20, 150, 60, 40)
    g.rectangle("fill", -100, 15, 300, 6)
    g.pop()
    note("state", r3(g.getColor()), g.getScissor(), g.getStackDepth())
    for i, mode in ["alpha", "add", "subtract", "multiply", "replace", "screen"]:
        g.setBlendMode(mode, "premultiplied" if mode == "multiply" else "alphamultiply")
        g.setColor(0.8, 0.5, 0.3, 0.7)
        g.rectangle("fill", 100 + i * 12, 140, 10, 30)
    g.setBlendMode("alpha")
    g.setColor(1, 1, 1)
    g.printf("aligned to the right, broken into lines", 5, 195, 120, "right")
    g.printf([[1, 0, 0], "red ", [0, 1, 0, 0.5], "green"], 130, 195, 100, "center")
    if love.keyboard.isDown("left"):
        g.print("left " .. love.mouse.getX(), 200, 220)

func keypressed(key, scancode, rep):
    note("down", key, rep)
    if key == "escape":
        love.event.quit(3)

let rc = love.run({load: load, update: update, draw: draw, keypressed: keypressed, keyreleased: k => note("up", k), textinput: s => note("text", s),
    mousepressed: (x, y, b) => note("press", x, y, b, love.mouse.isDown(1)), mousereleased: (x, y, b) => note("release", x, y, b),
    mousemoved: (x, y, dx, dy) => note("move", x, y, dx, dy), wheelmoved: (x, y) => note("wheel", y), focus: f => note("focus", f),
    quit: () => note("quit?")},
    {width: 260, height: 240, backend: "headless", args: ["a"], events: {
        2: [{"type": "key_down", key: "left", "repeat": false}, {"type": "text", text: "x"}],
        3: [{"type": "key_down", key: "left", "repeat": true}, {"type": "mouse_move", x: 30, y: 40}, {"type": "mouse_down", x: 31, y: 41, button: 1, clicks: 1}],
        4: [{"type": "mouse_up", x: 31, y: 41, button: 1}, {"type": "wheel", x: 0, y: 0, dy: 1}, {"type": "mouse_down", x: 1, y: 1, button: 3}],
        6: [{"type": "focus", on: false}],
        20: [{"type": "key_down", key: "escape", "repeat": false}]},
     on_frame: (n, c) => note("frame", n, c.hash()) if n in [1, 5, 19] else nil})
for l in log:
    if not l.starts_with("state"):
        print(l)
print([l for l in log if l.starts_with("state")][0])
print("exit", rc)

# love.math gives LÖVE's own numbers
love.math.setRandomSeed(42)
print([love.math.random(1, 100) for i in range(8)], love.math.random(6))
let r2 = love.math.newRandomGenerator(42, 0)
print(r2.random(1, 100), r2.getSeed(), r3([r2.randomNormal(), r2.randomNormal(2, 10)]))
let st = r2.getState()
let a = r2.random()
r2.setState(st)
print(a == r2.random())
print(r3([love.math.noise(0.3), love.math.noise(1.7, 2.2), love.math.noise(0.1, 5.5, 9.2), love.math.noise(1.5, 2.5, 3.5, 4.5)]))
let tr = love.math.newTransform(10, 20, 0.5, 2)
let p = tr.transformPoint(3, 4)
print(r3(p), r3(tr.inverseTransformPoint(p[0], p[1])))
print(love.math.triangulate(0, 0, 10, 0, 10, 10, 5, 5, 0, 10), love.math.isConvex(0, 0, 10, 0, 10, 10, 0, 10), love.math.isConvex(0, 0, 10, 0, 5, 5, 10, 10, 0, 10))
let bz = love.math.newBezierCurve(0, 0, 10, 20, 20, 0)
print(r3(bz.evaluate(0.5)), len(bz.render(3)), bz.getDerivative().evaluate(0))
print(love.math.colorFromBytes(255, 0, 51), love.math.colorToBytes(1, 0.5, 0))

# files: without directories everything stays in memory
let f = love.filesystem
f.createDirectory("save")
f.write("save/a.txt", "one\ntwo\n")
f.append("save/a.txt", "three")
print(f.read("save/a.txt"), f.lines("save/a.txt"), f.getInfo("save/a.txt"), f.getInfo("nope"), f.getDirectoryItems(""), f.getDirectoryItems("save"))
print(f.remove("save/a.txt"), f.getInfo("save/a.txt"), f.read("../etc"))
let sd = love.sound.newSoundData(44100, 44100, 16, 1)
let s = love.audio.newSource(sd)
s.play()
print(s.isPlaying(), s.getDuration(), love.audio.getActiveSourceCount())
try:
    g.newShader("x")
catch e:
    print(e.message)
try:
    g.circle("filled", 1, 1, 1)
catch e:
    print(e.kind, e.message)
