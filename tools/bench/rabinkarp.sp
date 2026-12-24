# rolling hash search
func run():
    let text = "the rain in spain stays mainly in the plain " * 20
    let pat = "mainly in"
    let m = len(pat)
    let q = 1000003
    let hp = 0
    let pw = 1
    for i in range(m):
        hp = (hp * 256 + pat[i]) % q
        if i > 0:
            pw = pw * 256 % q
    let found = 0
    for r in range(6000):
        let h = 0
        for i in range(m):
            h = (h * 256 + text[i]) % q
        for i in range(len(text) - m):
            if h == hp:
                found += 1
            h = ((h - text[i] * pw % q + q) * 256 + text[i + m]) % q
    print(found)
run()
