# map / filter / reduce through pipes and arrow functions
func keep(a, f):
    return a.filter(f)
func apply(a, f):
    return a.map(f)
func run():
    let data = [i % 101 for i in range(1000)]
    let s = 0
    for r in range(2000):
        let out = data |> apply(x => x + r) |> keep(x => x % 3 == 0) |> apply(x => x * 2)
        for v in out:
            s += v
    print(s)
run()
