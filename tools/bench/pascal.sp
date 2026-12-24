# Pascal's triangle rows, modulo
func run():
    let s = 0
    for r in range(200):
        let row = [1]
        for n in range(200):
            let next = [1]
            for i in range(len(row) - 1):
                next.append((row[i] + row[i + 1]) % 1000007)
            next.append(1)
            row = next
        for v in row:
            s = (s + v) % 1000007
    print(s)
run()
