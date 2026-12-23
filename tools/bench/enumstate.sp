# a state machine over an enum
enum State:
    Idle
    Running
    Waiting
    Done
func step(s, i):
    if s == State.Idle:
        return State.Running
    if s == State.Running:
        return State.Waiting if i % 5 == 0 else State.Running
    if s == State.Waiting:
        return State.Done if i % 3 == 0 else State.Running
    return State.Idle
func run():
    let s = State.Idle
    let done = 0
    for i in range(15000000):
        s = step(s, i)
        if s == State.Done:
            done += 1
    print(done, s == State.Idle)
run()
