# longest increasing subsequence by patience sorting
func run():
    let seed = 17
    let sum = 0
    for rep in range(60):
        let tails = []
        for i in range(30000):
            seed = (seed * 16807) % 2147483647
            let v = seed % 100000 + i
            let lo = 0
            let hi = len(tails)
            while lo < hi:
                let mid = (lo + hi) // 2
                if tails[mid] < v:
                    lo = mid + 1
                else:
                    hi = mid
            if lo == len(tails):
                tails.append(v)
            else:
                tails[lo] = v
        sum += len(tails)
    print(sum)
run()
