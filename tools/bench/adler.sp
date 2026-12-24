# Adler-32 and FNV-1a over a string
func run():
    let s = "abcdefghijklmnopqrstuvwxyz0123456789"
    let a = 1
    let b = 0
    let h = 0
    for r in range(80000):
        for i in range(len(s)):
            a = (a + s[i]) % 65521
            b = (b + a) % 65521
            h = (h * 31 + s[i]) % 1000003
    print(b * 65536 + a, h)
run()
