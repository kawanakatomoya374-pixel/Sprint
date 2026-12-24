func copy(a, b, n):
    let i = 0
    while i < n:
        a[i] = b[i]
        i += 1
func run():
    let a = [[0] for i in range(300)]
    let junk = []
    for r in range(400):
        junk = [[j, r] for j in range(500)]
    for r in range(300):
        let b = [[j, r, 7] for j in range(300)]
        copy(a, b, 300)
        b = nil
        for q in range(12):
            junk = [[j, r, q, "x" .. j] for j in range(400)]
        for j in range(300):
            let e = a[j]
            assert len(e) == 3 and e[0] == j and e[1] == r and e[2] == 7, "bad"
    print("ok")
run()
