# upper / replace / find / contains on short strings
func run():
    let words = ["alpha", "beta", "gamma", "delta", "epsilon"]
    let s = 0
    for i in range(500000):
        let w = words[i % 5]
        let u = w.upper()
        let r = w.replace("a", "o")
        s += len(u) + r.find("o") + (1 if w.contains("lt") else 0)
    print(s)
run()
