# mutual recursion
func is_even(n):
    if n == 0:
        return true
    return is_odd(n - 1)
func is_odd(n):
    if n == 0:
        return false
    return is_even(n - 1)
func run():
    let c = 0
    for i in range(30000):
        if is_even(i % 900):
            c += 1
    print(c)
run()
