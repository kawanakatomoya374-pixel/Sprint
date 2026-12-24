# bubble, insertion, selection, shell sort by hand
func run():
    let s = 0
    for r in range(100):
        let base = [(i * 7919 + r * 31) % 1009 for i in range(300)]
        let a = base.copy()
        let n = len(a)
        for i in range(n):
            for j in range(n - 1 - i):
                if a[j] > a[j + 1]:
                    a[j], a[j + 1] = a[j + 1], a[j]
        s += a[10]
        a = base.copy()
        for i in range(1, n):
            let v = a[i]
            let j = i - 1
            while j >= 0 and a[j] > v:
                a[j + 1] = a[j]
                j -= 1
            a[j + 1] = v
        s += a[20]
        a = base.copy()
        for i in range(n - 1):
            let m = i
            for j in range(i + 1, n):
                if a[j] < a[m]:
                    m = j
            let t = a[i]
            a[i] = a[m]
            a[m] = t
        s += a[30]
        a = base.copy()
        let gap = n // 2
        while gap > 0:
            for i in range(gap, n):
                let v = a[i]
                let j = i
                while j >= gap and a[j - gap] > v:
                    a[j] = a[j - gap]
                    j -= gap
                a[j] = v
            gap = gap // 2
        s += a[40]
    print(s)
run()
