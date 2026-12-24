# a generator consumed by a for loop
import coroutine
func upto(n):
    for i in range(n):
        yield i
func run():
    let s = 0
    for r in range(1000):
        for v in coroutine.create(func(): upto(1000)):
            s += v
    print(s)
run()
