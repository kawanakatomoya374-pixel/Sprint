let n = 150
let d = []
let seed = 3
for i in range(n):
    let row = []
    for j in range(n):
        seed = (seed * 75 + 74) % 65537
        row.append(0 if i == j else 1 + seed % 100)
    d.append(row)
for k in range(n):
    let dk = d[k]
    for i in range(n):
        let di = d[i]
        let dik = di[k]
        for j in range(n):
            let v = dik + dk[j]
            if v < di[j]:
                di[j] = v
let s = 0
for i in range(n):
    for j in range(n):
        s += d[i][j]
print(s)
