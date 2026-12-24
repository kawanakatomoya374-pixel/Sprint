# defer in a hot function
let box = [0]
func work(i):
    defer box.append(i)
    return box.pop() + i
func run():
    let s = 0
    for i in range(2000000):
        s += work(i)
    print(s, len(box))
run()
