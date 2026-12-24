# match on strings: a command interpreter
func run():
    let cmds = ["push", "add", "dup", "mul", "drop", "swap", "push", "nop"]
    let a = 1
    let b = 2
    let n = 0
    for i in range(6000000):
        match cmds[i % 8]:
            case "push":
                b = a
                a = i % 100
            case "add":
                a = (a + b) % 10007
            case "dup":
                b = a
            case "mul":
                a = (a * b + 1) % 10007
            case "drop":
                a = b
            case "swap":
                a, b = b, a
            case _:
                n += 1
    print(a, b, n)
run()
