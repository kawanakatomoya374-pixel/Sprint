# generator pipeline with coroutines
import coroutine
func producer(n):
    for i in range(n):
        yield i
    yield -1
func run():
    let s = 0
    for r in range(1500):
        let co = coroutine.create(func(): producer(1000))
        let v = coroutine.resume(co)
        while v >= 0:
            s += v
            v = coroutine.resume(co)
    print(s)
run()
