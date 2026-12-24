# build long strings by appending
func run():
    let s = 0
    for r in range(30):
        let out = ""
        for i in range(3000):
            out ..= "x" if i % 3 == 0 else "yz"
        s += len(out)
    print(s)
run()
