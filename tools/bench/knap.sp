let n = 200
let cap = 5000
let w = []
let v = []
let seed = 5
for i in range(n):
    seed = (seed * 75 + 74) % 65537
    w.append(1 + seed % 90)
    seed = (seed * 75 + 74) % 65537
    v.append(1 + seed % 500)
let dp = []
for c in range(cap + 1):
    dp.append(0)
for r in range(4):
    for i in range(n):
        let wi = w[i]
        let vi = v[i]
        let c = cap
        while c >= wi:
            let x = dp[c - wi] + vi
            if x > dp[c]:
                dp[c] = x
            c -= 1
print(dp[cap])
