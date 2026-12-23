# split and join CSV-like lines
func run():
    let line = "a1,b22,c333,d4444,e55555,f666666"
    let s = 0
    for i in range(150000):
        let parts = line.split(",")
        let j = parts.join(";")
        s += len(parts) + len(j) + len(parts[i % 6])
    print(s)
run()
