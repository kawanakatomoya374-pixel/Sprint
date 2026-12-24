# wrap text at a column
func run():
    let words = [("abcdefghij").slice(0, 1 + (i * 7) % 10) for i in range(400)]
    let s = 0
    for r in range(4000):
        let lines = []
        let cur = ""
        for w in words:
            if len(cur) + 1 + len(w) > 60:
                lines.append(cur)
                cur = w
            elif len(cur) == 0:
                cur = w
            else:
                cur = cur .. " " .. w
        lines.append(cur)
        s += len(lines) + len(lines.join("\n"))
    print(s)
run()
