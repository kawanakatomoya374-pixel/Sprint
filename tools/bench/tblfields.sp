# records with many fields updated in place
func run():
    let ps = []
    for i in range(200):
        ps.append({x: i, y: i * 2, vx: 1, vy: 2, hp: 100, score: 0})
    for r in range(20000):
        for p in ps:
            p.x += p.vx
            p.y += p.vy
            if p.x > 500:
                p.x = 0
                p.score += 1
            p.hp = p.hp + 1 if p.hp < 100 else 50
    let s = 0
    for p in ps:
        s += p.x + p.y + p.score + p.hp
    print(s)
run()
