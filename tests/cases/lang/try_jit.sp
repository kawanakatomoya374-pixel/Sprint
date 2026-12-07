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

# user code called from inside a try in a compiled loop: errors raised in the callee reach the handler of the caller
func leaf(x):
    return 100 // x
func mid(x):
    return leaf(x) + 1
func deep(n):
    if n == 0:
        return 1 // 0
    return deep(n - 1)
class Acc:
    let total = 0
    func add(self, v):
        self.total += 10 // v
        return self.total
    func init(self, v):
        self.total = 10 // v
func ucalls(n):
    let r = 0
    let errs = 0
    let a = Acc(1)
    for i in range(n):
        try:
            r += mid(i % 4)
            r += a.add(i % 3 + 1)
        catch e:
            errs += 1
    return [r, errs, a.total]
print(ucalls(4000))
func rec(n):
    let c = 0
    for i in range(n):
        try:
            c += deep(i % 5)
        catch e:
            c += 1
    return c
print(rec(1000))
func ctor(n):
    let c = 0
    for i in range(n):
        try:
            let o = Acc(i % 3)
            c += o.total
        catch e:
            c += 1000
    return c
print(ctor(3000))
func inner_try(x):
    try:
        return 10 // x
    catch e:
        return -1
func nested_calls(n):
    let c = 0
    for i in range(n):
        try:
            c += inner_try(i % 4)
            c += leaf(i % 5)
        catch e:
            c += 7
    return c
print(nested_calls(3000))
func after(n):
    let c = 0
    for i in range(n):
        try:
            c += leaf(1)
            c += [1, 2][i % 3]
        catch e:
            c += 1
    return c
print(after(3000))
