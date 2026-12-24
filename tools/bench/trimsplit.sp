# parse "key = value" lines
func run():
    let lines = []
    for i in range(500):
        lines.append(f"  key{i % 50} = {i * 3}  ")
    let s = 0
    for r in range(200):
        for l in lines:
            let p = l.find("=")
            let k = l.slice(0, p).trim()
            let v = to_int(l.slice(p + 1).trim())
            s += v + len(k)
    print(s)
run()
