# ** and math.sqrt / math.floor
import math
func run():
    let s = 0.0
    for i in range(2000000):
        let x = i % 100
        s += math.sqrt(x ** 2 + 1) + math.floor(x / 7) + x % 3 ** 2
    print(s)
run()
