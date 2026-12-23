# a Bloom filter with three integer hashes
func fill(n, v):
    let a = []
    a.reserve(n)
    for i in range(n):
        a.append(v)
    return a
func run():
    let m = 1000003
    let bits = fill(m, false)
    for i in range(100000):
        let k = i * 7 + 1
        bits[(k * 31) % m] = true
        bits[(k * 131 + 7) % m] = true
        bits[(k * 1009 + 13) % m] = true
    let positive = 0
    for rep in range(60):
        for k in range(200000):
            if bits[(k * 31) % m] and bits[(k * 131 + 7) % m] and bits[(k * 1009 + 13) % m]:
                positive += 1
    print(positive)
run()
