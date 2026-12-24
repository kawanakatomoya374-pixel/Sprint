# hex encoding and decoding through strings and arrays
func run():
    let digits = "0123456789abcdef"
    let hex = [digits[i:i + 1] for i in range(16)]
    let data = [(i * 37 + 11) % 256 for i in range(1024)]
    let total = 0
    for r in range(1200):
        let out = []
        for b in data:
            out.append(hex[b >> 4])
            out.append(hex[b & 15])
        let s = out.join("")
        for i in range(0, len(s), 2):
            let h = s[i]
            let l = s[i + 1]
            total += (h - 48 if h < 58 else h - 87) * 16 + (l - 48 if l < 58 else l - 87)
    print(total)
run()
