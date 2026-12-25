# the call trace of an error is written when it is asked for: long after the calls, through a collection, for deep recursion
func deep(n):
    if n == 0:
        throw error("bottom")
    return deep(n - 1) + 1
func keep(n):
    try:
        return deep(n)
    catch e:
        return e
func places(t):      # line:column in function (an image has another path)
    return [l[l.find(".sp:") + 4:len(l)] for l in t.split("\n") if l != ""]
let es = [keep(i % 7) for i in range(40)]
let junk = []
for i in range(20000):
    junk = [i, [i], {"a": i}]
print(len(es[3].trace.split("\n")), len(es[6].trace.split("\n")), es[3].trace == es[10].trace)
print(places(es[2].trace))
let e = keep(500)
print("omitted" in e.trace, e.line, e.trace == e.trace)
func inner():
    let m = {}
    return m["none"].x
try:
    inner()
catch e2:
    let t = e2.trace
    print(e2.message)
    print(places(t))
