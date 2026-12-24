# LZ77 with a window search over an int array
func run():
    let data = [((i * i) // 7 + i // 5) % 11 for i in range(3000)]
    let total = 0
    for r in range(40):
        let i = 0
        let n = len(data)
        while i < n:
            let best = 0
            let at = 0
            let j = i - 64 if i > 64 else 0
            while j < i:
                let k = 0
                while i + k < n and k < 18 and data[j + k] == data[i + k]:
                    k += 1
                if k > best:
                    best = k
                    at = i - j
                j += 1
            if best >= 3:
                total += at + best
                i += best
            else:
                total += data[i]
                i += 1
    print(total)
run()
