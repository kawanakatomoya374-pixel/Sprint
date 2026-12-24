# errors thrown and caught
func check(i):
    if i % 10 == 0:
        throw error("ValueError", "bad")
    return i % 7
func run():
    let s = 0
    let bad = 0
    for i in range(500000):
        try:
            s += check(i)
        catch e:
            if e.kind == "ValueError":
                bad += 1
    print(s, bad)
run()
