# arrays of strings: count, compare, move
func run():
    let names = ["ann", "bob", "cat", "dan", "eve", "fay", "gus"]
    let a = [names[(i * 5 + i // 7) % 7] for i in range(2000)]
    let s = 0
    for r in range(1800):
        for i in range(len(a) - 1):
            if a[i] == "cat":
                s += 1
            if a[i] == a[i + 1]:
                s += 2
        let t = a[0]
        a[0] = a[r + 1]
        a[r + 1] = t
    print(s)
run()
