func ints(n):
    let a = []
    for i in range(n):
        a.append(i * 3)
    return a

func floats(n):
    let a = []
    for i in range(n):
        a.append(i * 0.5)
    return a

func mixed(n):
    let a = []
    for i in range(n):
        if i % 100 == 99:
            a.append("s")
        else:
            a.append(i)
    return a

func filt(n):
    let a = []
    let seed = 1
    for i in range(n):
        seed = (seed * 75 + 74) % 65537
        if seed % 3 != 0:
            a.append(seed)
    return a

let a = ints(5000)
print(len(a), a[0], a[4999])
let f = floats(5000)
print(len(f), f[1], f[4999])
let m = mixed(1000)
print(len(m), m[98], m[99], m[100])
let g = filt(100000)
let s = 0
for x in g:
    s += x
print(len(g), s)
let pre = [1.5, 2.5]
for i in range(3000):
    pre.append(i)
print(len(pre), pre[2], pre[3001])
