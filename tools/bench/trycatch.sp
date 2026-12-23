# try / catch inside a loop, throwing now and then
func check(i):
    if i % 1000 == 999:
        throw error("Bad", "boom")
    return i % 7
func run():
    let s = 0
    let e_count = 0
    for i in range(1000000):
        try:
            s += check(i)
        catch e:
            e_count += 1
    print(s, e_count)
run()
