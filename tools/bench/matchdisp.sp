# match expression dispatch
func run():
    let s = 0
    for i in range(10000000):
        s += match i % 7:
            case 0 => 1
            case 1 => 3
            case 2 => i % 11
            case 3 => 5
            case 4 => -2
            case n if n > 5 => 7
            case _ => 0
    print(s)
run()
