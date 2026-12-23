# module-level variables updated in a hot loop
let total = 0
let count = 0
func bump(v):
    total += v
    count += 1
func run():
    for i in range(5000000):
        bump(i % 13)
    print(total, count)
run()
