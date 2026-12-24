# love.physics from Sprint: what callbacks may do to a world, errors in them, objects that outlive or lose their world
import love
import gc
import math
let P = love.physics
func world():
    let w = P.newWorld(0, 300)
    let floor = P.newBody(w, 0, 100)
    P.newFixture(floor, P.newRectangleShape(400, 20)).setUserData("floor")
    return w
func ball(w, x, y):
    let b = P.newBody(w, x, y, "dynamic")
    P.newFixture(b, P.newCircleShape(10)).setUserData(f"ball {x}")
    return b
func steps(w, n):
    for i in range(n):
        w.update(1 / 60)
func fails(f):
    try:
        f()
        print("no error")
    catch e:
        print(e.kind, "|", e.message)

# a body, a fixture and a joint destroyed inside a callback: gone after the step
let w = world()
let a = ball(w, 0, 80)
let b = ball(w, 50, 80)
let c = ball(w, 100, 60)
let j = P.newRopeJoint(b, c, 50, 80, 100, 60, 90)
let kept = {}
func begin(p, q, k):
    kept["contact"] = k
    if q.getBody() == a or p.getBody() == a:
        a.destroy()
        j.destroy()
        print("inside", a.isDestroyed(), w.isLocked(), k.isTouching())
    fails(() => w.update(1))
w.setCallbacks(begin)
steps(w, 60)
print(a.isDestroyed(), b.isDestroyed(), j.isDestroyed(), w.getBodyCount(), w.getJointCount(), w.getContactCount())
fails(() => a.getX())
fails(() => j.getMaxLength())
fails(() => P.newBody(w, "x"))
fails(() => P.newFixture(b, w))
fails(() => P.newDistanceJoint(b, b, 0, 0, 1, 1))
fails(() => P.newMouseJoint(b))
fails(() => b.setMassData(1, 2, 3))
fails(() => b.setType("solid"))
fails(() => P.setMeter(0))
fails(() => P.newChainShape(true, 1, 2, 3, 4))

# an error in a callback ends the step and reaches the caller; the world goes on
let w2 = world()
let d = ball(w2, 0, 75)
func bad(p, q, k):
    throw error("Oops", "in a callback")
w2.setCallbacks(bad)
fails(() => steps(w2, 60))
w2.setCallbacks()
steps(w2, 60)
print(math.round(d.getY()), w2.getCallbacks())
fails(() => w2.rayCast(0, 0, 0, 200, (f, x, y, nx, ny, t) => nil))
fails(() => w2.queryBoundingBox(-50, -50, 50, 50, bad))

# a filter that lets everything through the floor
let w3 = world()
let e = ball(w3, 0, 75)
w3.setContactFilter((p, q) => false)
steps(w3, 60)
print(e.getY() > 200, w3.getContactCount())

# parts keep their world alive, and a destroyed world takes them along
func orphan():
    let q = world()
    let o = ball(q, 1, 2)
    o.setUserData({name: "orphan", ring: [o]})
    return o
let o = orphan()
gc.collect()
for i in range(200):
    P.newWorld()
    P.newCircleShape(i + 1)
gc.collect()
print(o.getUserData().name, len(o.getFixtures()), o.getWorld().getBodyCount())
let shape = o.getFixtures()[0].getShape()
print(shape.getRadius(), shape.type(), shape.typeOf("Shape"), shape.typeOf("Body"))
o.getWorld().destroy()
fails(() => shape.getRadius())
fails(() => o.getX())
print(o.getUserData().name)
let last = world()
ball(last, 0, 80)
last.setCallbacks((p, q, k) => last.destroy())
steps(last, 1)
print("destroyed", last.isDestroyed())
fails(() => last.update(1))
print("contact", kept["contact"].type())
