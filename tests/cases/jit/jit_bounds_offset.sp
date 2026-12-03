# a[i - 1] / a[i + 1] in a range loop: the bounds are checked once at the entry; a loop that would run off either end still raises
func smooth(a, start, stop):
    let s = 0.0
    for i in range(start, stop):
        s += a[i - 1] + a[i] + a[i + 1]
    return s
let a = []
for i in range(40):
    a.append(i * 0.5)
let t = 0.0
for r in range(300):
    t += smooth(a, 1, 39)
print(t)
try:
    print(smooth(a, 1, 40))
catch e:
    print("past the end")
try:
    print(smooth(a, 0, 39))
catch e:
    print("before the start")
print(smooth(a, 1, 39))
