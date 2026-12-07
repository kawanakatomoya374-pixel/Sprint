# insert/delete churn, float keys and compaction in compiled loops
func churn(n):
    let t = {}
    let acc = 0
    for i in range(n):
        t[i % 64] = i
        t[(i + 32) % 64] = nil
        acc += len(t)
    let s = 0
    for k, v in t:
        s += k * 1000 + v % 7
    return [acc, len(t), s]
print(churn(20000))

func floats(n):
    let t = {}
    let acc = 0
    for i in range(n):
        t[i % 64 + 0.5] = i
        t[(i % 8) * 1.0] = i
        acc += 1
    let r = 0
    for k in range(8):
        r += t[k]
    return [len(t), acc, r, t[0.5], t[63.5], t[3], t[3.0]]
print(floats(3000))

func fget(t, n):
    let acc = 0
    for i in range(n):
        let v = t[i % 4 + 0.5]
        if v != nil:
            acc += v
        let w = t[i % 4 * 1.0]
        if w != nil:
            acc += w
    return acc
let ft = {}
ft[0.5] = 1
ft[1.5] = 2
ft[2] = 10
ft[3.0] = 20
print(fget(ft, 4000))

func nan(n):
    let t = {}
    let z = 0.0
    for i in range(n):
        t[(i - i) / 1.0 + 1e308 * 10.0 - 1e308 * 10.0] = 1
try:
    nan(10)
catch e:
    print("error", e)

func del(n):
    let t = {}
    for i in range(n):
        t[i] = i
    for i in range(n):
        t[i] = nil
        t[i] = nil
    t[5] = 5
    return [len(t), t[5], t[6]]
print(del(5000))
