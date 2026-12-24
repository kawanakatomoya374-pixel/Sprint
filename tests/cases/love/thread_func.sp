# love.thread in Sprint: a thread is a function; timeouts, a thread that waits for a thread, and nobody left to wait for
import love
love.open({backend: "headless"})
let T = love.thread
let jobs = T.newChannel()
let done = T.newChannel()
func worker(name, pause):
    while true:
        let j = jobs.demand()
        if j == "stop":
            return
        love.timer.sleep(pause)
        done.push([name, j, j * j])
let a = T.newThread(worker)
let b = T.newThread(worker)
a.start("a", 0.1)
b.start("b", 0.25)
for i in range(6):
    jobs.push(i)
for _ in range(6):
    print(done.demand())
jobs.push("stop")
jobs.push("stop")
let c = T.newThread(func(): [a.wait(), b.wait(), done.push("both over")])
c.start()
print(done.demand(), a.isRunning(), b.isRunning())
let t0 = love.timer.getTime()
print(done.demand(0.5), love.timer.getTime() - t0 >= 0.5)
try:
    done.demand()
catch e:
    print(e.message)
let bad = T.newThread(func(x): [1, 2][x])
bad.start(9)
bad.wait()
print(bad.getError())
