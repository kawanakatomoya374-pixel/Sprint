# function values looked up in a table by name
func op_add(a, b):
    return a + b
func op_sub(a, b):
    return a - b
func op_mix(a, b):
    return (a * 31 + b) % 65521
func run():
    let ops = {add: op_add, sub: op_sub, mix: op_mix}
    let names = ["add", "mix", "sub", "mix"]
    let acc = 1
    for i in range(10000000):
        acc = ops[names[i % 4]](acc, i % 1000)
    print(acc)
run()
