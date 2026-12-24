#!/usr/bin/env python3
"""Random programs around three kinds of compiled call: groups of mutually recursive int/bool functions (jit_pure.c), operator
methods in hot loops, and loops shared by many closures (jit_trace.c).  Every program must print the same with the JIT, with a threshold of 1 and without the JIT
(and with a second binary, when one is given).
usage: jitfuzz_calls.py SEED COUNT SPRINT [REFERENCE]"""
import os, random, subprocess, sys, tempfile

seed, count, sprint = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
ref = sys.argv[4] if len(sys.argv) > 4 else None


def group(r):
    n = r.randint(1, 4)
    ar = [r.randint(1, 3) for _ in range(n)]
    bools = [r.random() < 0.35 for _ in range(n)]

    def atom(f):
        return r.choice(["p%d" % r.randrange(ar[f]), str(r.randint(-3, 9))])

    def expr(f, d=2):
        if d == 0 or r.random() < 0.3:
            return atom(f)
        op = r.choice(["+", "-", "*", "%", "//", "+", "-"])
        if op in "%//":
            return "(%s %s %d)" % (expr(f, d - 1), op, r.choice([2, 3, 7, 10]))
        if op == "*":
            return "(%s %% 1000 * %s)" % (expr(f, d - 1), r.randint(-3, 5))
        return "(%s %s %s)" % (expr(f, d - 1), op, expr(f, d - 1))

    def cond(f):
        return "%s %s %s" % (expr(f, 1), r.choice(["<", "<=", ">", ">=", "==", "!="]), expr(f, 1))

    def call(f, g):   # the first argument always goes down, so every recursion ends
        a = ["p0 - %d" % r.randint(1, 3)] + [expr(f, 1) + " % 1000" if r.random() < .7 else atom(f) for _ in range(ar[g] - 1)]
        return "f%d(%s)" % (g, ", ".join(a))

    def value(f, g):
        c = call(f, g)
        if bools[f] == bools[g]:
            k = r.random()
            if k < 0.6:
                return c
            return "not " + c if bools[f] else "(%s + %s) %% 100003" % (c, expr(f, 1))
        return None if not bools[f] else cond(f)

    out = []
    for f in range(n):
        out.append("func f%d(%s):" % (f, ", ".join("p%d" % i for i in range(ar[f]))))
        base = r.choice(["true", "false", cond(f)]) if bools[f] else expr(f)
        out += ["    if p0 <= %d:" % r.randint(0, 2), "        return " + base]
        for _ in range(r.randint(0, 2)):
            g = r.randrange(n)
            if bools[g] and r.random() < 0.7:
                out.append("    if %s%s:" % (r.choice(["", "not "]), call(f, g)))
            else:
                out.append("    if %s:" % cond(f))
            v = value(f, r.randrange(n)) or expr(f)
            out.append("        return " + v)
        same = [g for g in range(n) if bools[g] == bools[f]]
        out.append("    return " + (value(f, r.choice(same)) or "0"))
    for f in range(n):
        out += ["for i in range(%d):" % r.randint(5, 60),
                "    print(f%d(%s))" % (f, ", ".join(["i % 9"] + [str(r.randint(-5, 9)) for _ in range(ar[f] - 1)]))]
    if r.random() < 0.3:
        out.append("print(f0(%s))" % ", ".join(["i % 13"] + [r.choice(["1.5", "7", "true"]) for _ in range(ar[0] - 1)]))
    return out


OPS = [("+", "__add"), ("-", "__sub"), ("*", "__mul"), ("/", "__div"), ("//", "__floordiv"), ("%", "__mod")]


def hooks(r):
    out = []
    ncls = r.randint(1, 2)
    for c in range(ncls):
        out += ["class C%d:" % c, "    let a = 0", "    let b = 0", "    func init(self, a, b):", "        self.a = a", "        self.b = b"]
        for sym, name in OPS:
            t = r.randrange(ncls) if r.random() < .3 else c
            body = ["        return C%d((self.a + o.a * %d) %% 10007, self.b %s o.b)" % (t, r.randint(-2, 3), r.choice("+-"))]
            if r.random() < 0.3:
                body = ["        if o.a > %d:" % r.randint(0, 5000), "            return C%d(self.b, %d)" % (t, r.randint(0, 9))] + body
            if r.random() < 0.15:
                body = ["        self.b = self.b + 1", "        return self"]
            out.append("    func %s(self, o):" % name)
            out += body
    out += ["func run(n):", "    let s = 0"]
    names = ["x", "y", "z"]
    for v in names:
        out.append("    let %s = C%d(%d, %s)" % (v, r.randrange(ncls), r.randint(-9, 99), r.choice(["1", "2", "0.5"])))
    out += ["    let x0 = x", "    for i in range(n):"]
    for _ in range(r.randint(1, 4)):
        e = "%s %s %s" % (r.choice(names), r.choice(OPS)[0], r.choice(names + ["C0(i, 1)"]))
        if r.random() < 0.3:
            e = "(%s) %s %s" % (e, r.choice(OPS)[0], r.choice(names))
        st = "%s = %s" % (r.choice(names), e)
        k = r.random()   # other names for the same object, writes through them
        if k < 0.12:
            st = "%s = %s" % (r.choice(names), r.choice(names))
        elif k < 0.2:
            st = "%s.%s += %d" % (r.choice(names), r.choice("ab"), r.randint(1, 5))
        elif k < 0.3:
            st = "%s = C0(%s.b, i)" % (r.choice(names), r.choice(names))
        if r.random() < 0.25:
            out += ["        if i %% %d == 0:" % r.randint(2, 9), "            " + st]
        else:
            out.append("        " + st)
    out += ["        s = (s + %s.a) %% 1000003" % r.choice(names), "    print(s, x.a, x.b, y.a, y.b, z.a, z.b, x == y, y == z, x == z, x == x0, y == x0)"]
    out += ["run(%d)" % r.randint(50, 900) for _ in range(2)]
    if r.random() < 0.3:
        out.append("print((C0(1, 2) + %s).a)" % r.choice(["3", '"q"', "nil"]))
    return out


def closures(r):   # one loop shared by many closures: captured variables, other bodies, functions that change type or raise
    def lam():
        x = r.choice(["x", "x + k", "x * %d" % r.randint(-3, 5), "k - x", "x %% %d" % r.randint(2, 9), "x + a[x % len(a)]", "x + g", "x + 0.5" if r.random() < .3 else "x"])
        return "%s => %s" % ("x", r.choice([x, "(%s) + (%s)" % (x, r.choice(["1", "k", "g"])), x]))
    def pred():
        return "x => " + r.choice(["x %% %d == 0" % r.randint(2, 5), "x > k", "x < g", "x != k", "x + k > %d" % r.randint(0, 200), "not (x > k)"])
    out = ["let g = %d" % r.randint(0, 50), "let a = [%s]" % ", ".join(str(r.randint(0, 99)) for _ in range(r.randint(1, 9))),
           "func each(t, f):", "    let s = 0", "    for x in t:", "        s = (s * 3 + f(x)) % 1000003", "    return s",
           "func twice(t, f, h):", "    let s = 0", "    for x in t:", "        s = (s + f(x) - h(x)) % 1000003", "    return s",
           "func sum(t):", "    return each(t, x => x)",
           "let d = [i * %d %% 101 for i in range(%d)]" % (r.randint(1, 50), r.randint(1, 150)), "let s = 0"]
    out.append("for k in range(%d):" % r.randint(5, 60))
    for _ in range(r.randint(2, 5)):
        k = r.random()
        if k < .3: e = "each(d, %s)" % lam()
        elif k < .5: e = "twice(d, %s, %s)" % (lam(), lam())
        elif k < .7: e = "sum(d.map(%s))" % lam()
        elif k < .85: e = "sum(d.filter(%s))" % pred()
        elif k < .93: e = "len(d.filter(%s))" % pred()
        else: e = "d.reduce((p, x) => (p + x + k) % 1009, 0)"
        out.append("    s = (s * 7 + %s) %% 1000003" % e)
    if r.random() < .3:
        out.append("    g += 1")
    if r.random() < .2:
        out += ["    if k == %d:" % r.randint(3, 40), '        d[%d] = %s' % (0, r.choice(["1.5", '"s"', "nil", "true"]))]
    return out + ["    if k % 5 == 0:", "        print(s)", "print(s, g)"]


def run(cmd, env=None):
    e = dict(os.environ, **(env or {}))
    p = subprocess.run(cmd, capture_output=True, timeout=60, env=e)
    return p.returncode, p.stdout, p.stderr


bad = 0
with tempfile.TemporaryDirectory() as d:
    path = os.path.join(d, "f.sp")
    for k in range(count):
        r = random.Random(seed * 1000003 + k)
        src = "\n".join((group, hooks, closures)[k % 3](r)) + "\n"
        with open(path, "w") as fh:
            fh.write(src)
        want = run([ref or sprint, "run", "--no-jit", path])
        got = [run([sprint, "run", path]), run([sprint, "run", path], {"SPRINT_JIT_THRESHOLD": "1"})]
        if ref:
            got.append(run([sprint, "run", "--no-jit", path]))
        if any(g != want for g in got):
            bad += 1
            keep = "jitfuzz_calls_%d_%d.sp" % (seed, k)
            with open(os.path.join(tempfile.gettempdir(), keep), "w") as fh:
                fh.write(src)
            print("MISMATCH", keep, [g[0] for g in got], want[0], want[2][:200])
print("programs %d  mismatches %d" % (count, bad))
sys.exit(bad != 0)
