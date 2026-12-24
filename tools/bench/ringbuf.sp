# ring buffer in an array with a moving average
func run():
    let cap = 64
    let buf = [0 for i in range(cap)]
    let head = 0
    let sum = 0
    let best = 0
    for i in range(8000000):
        let v = (i * 7919) % 1009
        sum += v - buf[head]
        buf[head] = v
        head += 1
        if head == cap:
            head = 0
        if sum > best:
            best = sum
    print(best, sum)
run()
