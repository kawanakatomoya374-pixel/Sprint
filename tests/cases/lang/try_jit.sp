# try blocks inside compiled loops: the handler is live while compiled code runs, errors found there reach the catch
func safe_div(n):
    let ok = 0
    let bad = 0
    for i in range(n):
        try:
            let x = 100 // (i % 4)
            ok += x
        catch e:
            bad += 1
    return [ok, bad]
print(safe_div(4000))

func idx(n):
    let a = [1, 2, 3]
    let t = {"a": 1}
    let s = 0
    let errs = 0
    for i in range(n):
        try:
            s += a[i % 5]
            s += t["a"]
        catch e:
            errs += 1
    return [s, errs]
print(idx(4000))

func nested(n):
    let r = 0
    for i in range(n):
        try:
            try:
                r += 10 // (i % 3)
            catch e:
                r += 1
            r += 100 // (i % 5)
        catch e2:
            r += 1000
    return r
print(nested(3000))

func brk(n):
    let c = 0
    for i in range(n):
        try:
            if i % 7 == 6:
                continue
            if i == n - 3:
                break
            c += 1
        catch e:
            c += 1000
    return c
print(brk(100))

func msg(n):
    let last = ""
    let k = 0
    for i in range(n):
        try:
            let q = [1][i + 1]
            k += q
        catch e:
            last = to_string(e)
    return last
print(msg(10))

func inner_fn(x):
    return 10 // x
func calls(n):
    let r = 0
    for i in range(n):
        try:
            r += inner_fn(i % 3)
        catch e:
            r += 100
    return r
print(calls(3000))

func catch_throws(n):
    let r = 0
    for i in range(n):
        try:
            try:
                r += 1 // 0
            catch e:
                r += [0][5]
        catch e2:
            r += 1
    return r
print(catch_throws(1000))

func uncaught(n):
    let r = 0
    for i in range(n):
        try:
            r += 1
        catch e:
            r += 2
    return r + 1 // (n - n)
try:
    print(uncaught(100))
catch e:
    print("outer", e)
