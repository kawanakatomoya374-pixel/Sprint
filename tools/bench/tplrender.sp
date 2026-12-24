# template rendering: find, slice, table lookup, join
func render(t, vars):
    let out = []
    let i = 0
    while true:
        let a = t.find("{{", i)
        if a < 0:
            out.append(t.slice(i))
            break
        let b = t.find("}}", a)
        out.append(t.slice(i, a))
        out.append(vars[t.slice(a + 2, b)])
        i = b + 2
    return out.join("")
func run():
    let t = "<li id='{{id}}'><b>{{name}}</b> costs {{price}} ({{note}})</li>"
    let s = 0
    for i in range(100000):
        s += len(render(t, {id: to_string(i), name: "widget", price: "12.50", note: "ok"}))
    print(s)
run()
