# `not cond` feeding a branch inside a hot loop
func run(n):
    let s = 0
    for i in range(n):
        if not (i % 3 == 0):
            s = s + i
        if not (i < 100000):
            s = s - 1
    return s
print(run(200000))
