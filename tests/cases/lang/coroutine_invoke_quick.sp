import coroutine

# coroutine.resume / coroutine.status written as INVOKE take a fast path once the site has seen the coroutine module;
# every other receiver or argument shape must still behave exactly like a normal call.
func gen(n):
    let i = 0
    while i < n:
        yield i
        i += 1

# same call site, run many times (the site cache is filled by the first call)
let co = coroutine.create(func(): gen(5))
let total = 0
while coroutine.status(co) != "dead":
    let v = coroutine.resume(co)
    if coroutine.status(co) == "dead":
        break
    total += v
print("total", total, coroutine.status(co))

# resuming a dead coroutine is an error, also at a cached site
func try_resume(c):
    try:
        return coroutine.resume(c)
    catch e:
        return e.kind
let c2 = coroutine.create(func(): gen(1))
print(try_resume(c2), try_resume(c2), try_resume(c2), coroutine.status(c2))

# the same site sees a non-coroutine argument
func resume_any(x):
    try:
        return coroutine.resume(x)
    catch e:
        return e.kind
let c3 = coroutine.create(func(): gen(3))
print(resume_any(c3), resume_any(7), resume_any(c3), resume_any("x"))
func status_any(x):
    try:
        return coroutine.status(x)
    catch e:
        return e.kind
print(status_any(c3), status_any(nil), status_any(c3))

# other receivers with methods called resume / status
class Tracker:
    let n = 0
    func resume(self, k):
        self.n += k
        return self.n
    func status(self, k):
        return "tracker" .. to_string(k)
let t = Tracker()
func drive(o, k):
    return o.resume(k)
print(drive(t, 2), drive(t, 3), t.status(9))
let tbl = {"resume": func(x): x * 2, "status": func(x): "s" .. to_string(x)}
print(tbl.resume(21), tbl.status(4))

# a coroutine resumed from inside another coroutine through the quickened site
func outer():
    let inner = coroutine.create(func(): gen(3))
    while coroutine.status(inner) != "dead":
        let v = coroutine.resume(inner)
        if coroutine.status(inner) == "dead":
            break
        yield v * 10
let oc = coroutine.create(func(): outer())
let outs = []
while coroutine.status(oc) != "dead":
    let v = coroutine.resume(oc)
    if coroutine.status(oc) == "dead":
        break
    outs.append(v)
print(outs)
