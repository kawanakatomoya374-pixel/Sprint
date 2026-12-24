# 32-bit xorshift and a bucket count
func run():
    let x = 2463534242
    let b = [0 for i in range(16)]
    for i in range(15000000):
        x = x ^ ((x << 13) & 0xFFFFFFFF)
        x = x ^ (x >> 17)
        x = x ^ ((x << 5) & 0xFFFFFFFF)
        b[x & 15] += 1
    print(x, b[0], b[7])
run()
