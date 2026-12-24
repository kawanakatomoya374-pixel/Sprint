import coroutine
# a plain `finally` block is copied in place: it runs on every way out, sees the names of the statement's surroundings, also
# runs for a panic and a closed coroutine, and its own error is noted as suppressed
func normal():
    let s = 0
    let n = 0
    for i in range(3000):
        try:
            s += i % 3
        finally:
            n += 1
    print(s, n)
func ret(i, log):
    let x = "outer"
    try:
        let x = "inner"
        if i > 0:
            return x .. " returned"
    finally:
        log.append(x)
    return "fell"
func brk():
    let log = []
    for i in range(10):
        try:
            if i == 2:
                continue
            if i == 5:
                break
            log.append(i)
        finally:
            for j in range(3):
                if j == 1:
                    break
                log.append(-i)
    print(log)
func value():
    let v = 1
    try:
        return v
    finally:
        v += 100
func nested():
    let log = []
    try:
        try:
            try:
                return "r"
            finally:
                log.append("a")
        finally:
            log.append("b")
    finally:
        print(log.length if false else len(log), log)
func caught(k):
    let log = []
    try:
        try:
            if k == 1:
                throw error("ValueError", "body")
            if k == 2:
                panic("stop")
            if k == 3:
                [1][5]
        catch e:
            log.append("catch " .. e.message)
            if k == 3:
                throw error("TypeError", "from catch")
        finally:
            log.append("finally")
    catch e2:
        log.append("outer " .. e2.message)
    print(log)
func both(k):
    let z = 0
    try:
        try:
            if k > 0:
                throw error("ValueError", "first")
        finally:
            z = 1 // 0
    catch e:
        print(e.kind, e.message, e.suppressed?.message)
func in_defer(log):
    defer log.append("defer")
    try:
        defer log.append("inner defer")
        throw error("ValueError", "x")
    finally:
        log.append("finally")
func gen(log):
    try:
        yield 1
        yield 2
    finally:
        log.append("closed")
func uncaught():
    let n = [0]
    try:
        panic("boom")
    finally:
        print("finally before the panic ends")
normal()
let l = []
for i in range(2000):
    ret(i % 2, l)
print(ret(1, l), ret(0, l), len(l), l[0], l[1])
brk()
print(value())
print(nested())
for k in range(4):
    if k != 2:
        caught(k)
for i in range(100):
    both(i % 2 if i < 2 else 0)
    if i > 2:
        break
let log = []
try:
    in_defer(log)
catch e:
    print(e.message, log)
let lg = []
let co = coroutine.create(func(): gen(lg))
print(coroutine.resume(co), lg)
coroutine.close(co)
print(lg)
uncaught()
