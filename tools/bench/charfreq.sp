# letter frequency through a table with string keys and an int array
func run():
    let text = "it was the best of times it was the worst of times"
    let counts = [0 for i in range(256)]
    let total = 0
    for r in range(300000):
        for c in text:
            counts[c] += 1
    let t = {}
    for r in range(20000):
        for i in range(len(text)):
            let ch = text[i:i + 1]
            t[ch] = (t[ch] ?? 0) + 1
    for i in range(256):
        total = (total * 7 + counts[i]) % 1000003
    print(total, t["t"], t[" "])
run()
