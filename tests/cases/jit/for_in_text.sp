func f(text):
    let s = 0
    for c in text:
        s = (s * 31 + c) % 1000003
    return s
func g(t):
    let s = 0
    for k, v in t:
        s += v
    for k in t:
        s += 1
    return s
func run():
    let a = "hello world, this is ascii text "
    let b = "日本語とascii混在テキスト😀é "
    let long = a.repeat(200)
    let mix = b.repeat(200)
    let s = 0
    for i in range(300):
        s += f(a) + f(b) + f("") + f("x")
    print(s, f(long), f(mix))
    let t = {a: 1, b: 2, c: 3}
    for i in range(3000):
        s += g(t)
    print(s)
    for c in "abc":
        print(c)
    let n = 0
    for i in range(2000):
        for c in "abcé":
            n += c
        for k, v in t:
            n += v
    print(n)
    try:
        for i, c in "ab":
            print(i)
    catch e:
        print(e.kind, e.message)
    let m = 0
    for c in long:
        if c == 32:
            continue
        for d in "xy":
            m += c * d
    print(m)
run()
