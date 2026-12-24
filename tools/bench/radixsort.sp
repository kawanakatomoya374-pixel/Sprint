# LSD radix sort with buckets as arrays
func run():
    let s = 0
    for r in range(200):
        let a = [(i * 1103515 + r * 12345) % 1000003 for i in range(5000)]
        let shift = 0
        while shift < 20:
            let count = [0 for i in range(257)]
            for v in a:
                count[((v >> shift) & 255) + 1] += 1
            for i in range(256):
                count[i + 1] += count[i]
            let out = [0 for i in range(len(a))]
            for v in a:
                let d = (v >> shift) & 255
                out[count[d]] = v
                count[d] += 1
            a = out
            shift += 8
        s += a[100] + a[4000]
    print(s)
run()
