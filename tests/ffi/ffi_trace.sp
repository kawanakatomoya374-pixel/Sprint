# prepared pure C functions called from loops that the trace JIT compiles: the results, int/double mixes,
# narrow results and a callee or argument type that changes mid-loop must all match the interpreter
import ffi
ffi.cdef("double hypot(double a, double b); double pow(double x, double y); double fmod(double a, double b); int abs(int x); long labs(long x); double floor(double x); double fabs(double x);")
let c = ffi.open(nil)
let hyp = c.fn("hypot")
let pw = c.fn("pow")
let fm = c.fn("fmod")
let iabs = c.fn("abs")
let lab = c.fn("labs")
let fl = c.fn("floor")

func mix(n):
    let a = []
    for i in range(64):
        a.append(to_float(i) * 0.5 - 7.0)
    let s = 0.0
    for r in range(n):
        for i in range(64):
            s += hyp(a[i], 3.0) * 0.001 + pw(a[i] * a[i], 0.5)
    return s
print(mix(300))

# int arguments for double parameters, a double mixed with live values in many registers
func live(n):
    let s = 0.0
    let u = 1.5
    let v = 2.5
    let w = 0
    for i in range(n):
        let t = hyp(i, 4)
        s += t + u * v
        u = u * 1.0000001
        v = v + 0.001
        w += i % 7
    return s + u + v + w
print(live(5000))

# a 32-bit result is sign-extended; a 64-bit one stays 64-bit
func ints(n):
    let s = 0
    for i in range(n):
        s += iabs(i - 2500) + lab(i * 3 - 7000)
    return s
print(ints(5000))

func mod(n):
    let s = 0.0
    for i in range(n):
        s += fm(to_float(i) + 0.25, 7.0)
    return s
print(mod(4000))

# the argument turns into an int halfway through, and then a string: the compiled loop must give way to the interpreter
func change(n):
    let s = 0.0
    for i in range(n):
        let x = to_float(i) if i < n / 2 else i
        s += fl(x * 0.5)
    return s
print(change(4000))
func bad(n):
    let s = 0.0
    for i in range(n):
        s += fl("x" if i == n - 1 else i * 0.5)
    return s
try:
    bad(3000)
catch e:
    print(e.kind)
