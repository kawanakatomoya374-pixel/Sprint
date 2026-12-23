# throw / catch through two call levels (Lua: error / pcall)
func check(i):
    if i % 7 == 0:
        throw error("ValueError", "seven")
    return i
func middle(i):
    return check(i) * 2
func run():
    let sum = 0
    let caught = 0
    for i in range(1500000):
        try:
            sum += middle(i)
        catch e:
            caught += 1
    print(sum, caught)
run()
