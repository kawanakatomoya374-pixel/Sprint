# functions that take values of several types and test type(v); tables of functions looked up by a changing name
func size(v):
    if type(v) == "string":
        return len(v)
    elif type(v) == "array":
        let s = 0
        for i in range(len(v)):
            s += size(v[i])
        return s + len(v)
    elif type(v) == "table":
        return len(v) * 100
    return 1
let vals = ["abc", [1, "xy", [2, 3]], {a: 1, b: 2}, 5, nil, "日本", []]
let t = 0
for r in range(300):
    for v in vals:
        t += size(v)
print(t)
# the variable changes its type after the test
func odd(v):
    if type(v) == "array":
        v = "four"
        return len(v)
    return len(v)
let o = 0
for i in range(300):
    o += odd([1, 2]) + odd("s") + odd({k: 1})
print(o)
try:
    print(odd(5))
catch e:
    print(e.kind)
func add(a, b):
    return a + b
func sub(a, b):
    return a - b
func mix(a, b):
    return (a * 31 + b) % 65521
let ops = {add: add, sub: sub, mix: mix, name: "ops"}
let names = ["add", "mix", "sub", "mix"]
func run(n):
    let acc = 1
    for i in range(n):
        acc = ops[names[i % 4]](acc, i % 1000)
    return acc
print(run(5000))
names[3] = "name"
try:
    print(run(5000))
catch e:
    print(e.kind)
