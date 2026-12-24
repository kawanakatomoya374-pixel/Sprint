# math.abs / math.max / math.min / math.floor in a loop
import math
func run():
    let s = 0
    for i in range(10000000):
        let x = i % 1000 - 500
        s += math.abs(x) + math.max(x, 10) + math.min(x, -10) + math.floor(x / 3)
    print(s)
run()
