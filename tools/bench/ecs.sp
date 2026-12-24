# entity component system: components in tables keyed by id, systems as functions
func move(world, dt):
    let vel = world.vel
    for id, p in world.pos:
        let v = vel[id]
        if v != nil:
            p.x += v.x * dt
            p.y += v.y * dt
func bounce(world):
    let vel = world.vel
    for id, p in world.pos:
        let v = vel[id]
        if v != nil:
            if p.x < 0.0 or p.x > 100.0:
                v.x = -v.x
            if p.y < 0.0 or p.y > 100.0:
                v.y = -v.y
func run():
    let w = {pos: {}, vel: {}}
    for i in range(500):
        w.pos[i] = {x: i % 100 * 1.0, y: i % 77 * 1.0}
        if i % 3 != 0:
            w.vel[i] = {x: (i % 5 - 2) * 1.0, y: (i % 3 - 1) * 2.0}
    for t in range(6000):
        move(w, 0.5)
        bounce(w)
    let s = 0.0
    for id, p in w.pos:
        s += p.x + p.y
    print(s)
run()
