func rc4_init(S, key):
    for i in range(256):
        S[i] = i
    let j = 0
    for i in range(256):
        j = (j + S[i] + key[i % len(key)]) & 255
        let t = S[i]
        S[i] = S[j]
        S[j] = t
func rc4_run(S, n):
    let i = 0
    let j = 0
    let acc = 0
    for k in range(n):
        i = (i + 1) & 255
        j = (j + S[i]) & 255
        let t = S[i]
        S[i] = S[j]
        S[j] = t
        acc = (acc * 31 + S[(S[i] + S[j]) & 255]) & 16777215
    return acc
let S = []
for i in range(256):
    S.append(0)
let key = [11, 22, 33, 44, 55, 66, 77, 88]
let total = 0
for r in range(40):
    rc4_init(S, key)
    total = (total + rc4_run(S, 200000)) & 16777215
print(total)
