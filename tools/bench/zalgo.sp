# Z function over a string
from math import min2
func zfunc(s):
    let n = len(s)
    let z = [0 for i in range(n)]
    let l = 0
    let r = 0
    for i in range(1, n):
        let k = 0
        if i < r:
            k = min2(r - i, z[i - l])
        while i + k < n and s[k] == s[i + k]:
            k += 1
        z[i] = k
        if i + k > r:
            l = i
            r = i + k
    return z
func run():
    let s = "abacabadabacabaeabacabadabacaba#" * 40
    let total = 0
    for r in range(3000):
        let z = zfunc(s)
        total += z[len(z) - 32] + z[r % 1000]
    print(total)
run()
