# escape characters by scanning bytes
func esc(s):
    let out = []
    let start = 0
    for i in range(len(s)):
        let c = s[i]
        let r = nil
        if c == 60:
            r = "&lt;"
        elif c == 62:
            r = "&gt;"
        elif c == 38:
            r = "&amp;"
        if r != nil:
            out.append(s.slice(start, i))
            out.append(r)
            start = i + 1
    if start == 0:
        return s
    out.append(s.slice(start))
    return out.join("")
func run():
    let src = ["a < b && c > d", "plain text without any", "<tag attr=1>value</tag>"]
    let s = 0
    for i in range(300000):
        s += len(esc(src[i % 3]))
    print(s)
run()
