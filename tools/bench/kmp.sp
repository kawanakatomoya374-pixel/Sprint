import str
# Knuth-Morris-Pratt substring search over bytes
func fill(n, v):
    let a = []
    a.reserve(n)
    for i in range(n):
        a.append(v)
    return a
func run():
    let seed = 11
    let text = []
    for i in range(4000000):
        seed = (seed * 16807) % 2147483647
        text.append(97 + seed % 3)
    let total = 0
    for pat in ["abc", "aabaa", "cabcab", "bbbb", "acbacbacb"]:
        let p = str.to_bytes(pat)
        let m = len(p)
        let fail = fill(m, 0)
        let k = 0
        for i in range(1, m):
            while k > 0 and p[i] != p[k]:
                k = fail[k - 1]
            if p[i] == p[k]:
                k += 1
            fail[i] = k
        let q = 0
        for c in text:
            while q > 0 and c != p[q]:
                q = fail[q - 1]
            if c == p[q]:
                q += 1
            if q == m:
                total += 1
                q = fail[q - 1]
    print(total)
run()
