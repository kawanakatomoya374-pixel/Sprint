#!/usr/bin/env python3
# `let v = t[k]; if v != nil:` ending a loop body (TraceJIT skips to the next turn inside the trace): random assignments before and inside the
# block, the interpreter against the JIT.  usage: jitfuzz_skip.py FROM COUNT BIN
import random, subprocess, sys, tempfile, os

def gen(seed):
    r = random.Random(seed)
    fl = ["a", "b"]          # floats
    it = ["m", "n"]          # integers
    isf = r.random() < 0.5
    def iexpr(inside):
        pool = ["id", "1", "7", "m", "n", "k"] + (["v.i", "v.i"] if inside else [])
        return r.choice(pool) if r.random() < 0.6 else "%s %s %s" % (r.choice(pool), r.choice("+-"), r.choice(pool))
    def fexpr(inside):
        pool = ["x", "1.5", "a", "b", "p.x"] + (["v.x", "v.x"] if inside else [])
        return r.choice(pool) if r.random() < 0.6 else "%s %s %s" % (r.choice(pool), r.choice("+-"), r.choice(pool))
    def stmt(inside):
        c = r.random()
        if c < 0.35:
            t = r.choice(it); return "%s %s %s" % (t, r.choice(["=", "+="]), iexpr(inside))
        if c < 0.7:
            t = r.choice(fl); return "%s %s %s" % (t, r.choice(["=", "+="]), fexpr(inside))
        if c < 0.82:
            return "p.x %s %s" % (r.choice(["=", "+="]), fexpr(inside))
        if c < 0.9:
            return "g %s %s" % (r.choice(["=", "+="]), iexpr(inside))
        return "if %s > %s:\n%s    %s += 1" % (r.choice(it), r.choice(["3", "100", "id"]), "%s", r.choice(it))
    def block(k, inside, ind):
        out = []
        for _ in range(k):
            s = stmt(inside)
            if "%s" in s: s = s % ind
            out.append(ind + s)
        return out
    before = block(r.choice([0, 0, 0, 1, 2]), False, " " * 8)
    after = block(r.randint(1, 4), True, " " * 12)
    if r.random() < 0.35:   # only values that are there before the read
        after = [" " * 12 + r.choice(["m = id", "n = m", "a = x", "b = a", "n = k", "p.x += v.x", "p.x = v.x", "a = p.x"]) for _ in range(r.randint(1, 3))]
    keep = r.choice(["i % 3 != 0", "i % 50 == 7", "i < 90", "i > 10", "i % 2 == 0", "i != 99"])
    val = r.choice(["{i: i % 9, x: (i % 7) * 0.5}", "V(i % 9, (i % 7) * 0.5)"])
    key = r.choice(["i", "i * 1000"])
    again = "{i: 4, x: 1.5}" if val[0] == "{" else "V(4, 1.5)"
    lines = ["let g = 0", "class V:", "    let i = 0", "    let x = 0.0", "    func init(self, i, x):", "        self.i = i", "        self.x = x", "",
             "func go(pos, vel, x, k):", "    let m = 0", "    let n = 5", "    let a = 0.0", "    let b = 2.0", "    for id, p in pos:"]
    lines += before + ["        let v = vel[id]", "        if v != nil:"] + after
    lines += ["    return [m, n, a, b]", "", "func run():", "    let pos = {}", "    let vel = {}", "    for i in range(100):",
              "        pos[%s] = {x: i * 1.0}" % key, "        if %s:" % keep, "            vel[%s] = %s" % (key, val),
              "    let t = 0.0", "    for f in range(150):", "        let r = go(pos, vel, f * 0.5, f)",
              "        if f % 31 == 0 or f > 147:", "            print(r, g)", "        if f == 90:",
              "            vel[%s] = nil" % ("7" if key == "i" else "7000"), "            vel[%s] = %s" % (("1", again) if key == "i" else ("1000", again)),
              "    for id, p in pos:", "        t += p.x", "    print(t, g)", "", "run()"]
    src = "\n".join(lines) + "\n"
    return src

def main():
    first, count, binp = int(sys.argv[1]), int(sys.argv[2]), os.path.abspath(sys.argv[3])
    bad = skips = 0
    d = tempfile.mkdtemp()
    for seed in range(first, first + count):
        path = os.path.join(d, "s.sp")
        open(path, "w").write(gen(seed))
        ref = subprocess.run([binp, "run", "--no-jit", path], capture_output=True, text=True, timeout=60)
        got = subprocess.run([binp, "run", path], capture_output=True, text=True, timeout=60, env=dict(os.environ, SPRINT_TRACE_JIT_DEBUG="1"))
        skips += "a missing entry skips" in got.stderr
        if "NameError" in ref.stderr or "ParseError" in ref.stderr:
            print("BROKEN generator, seed", seed, ref.stderr[:300]); sys.exit(2)
        if (ref.stdout, ref.returncode) != (got.stdout, got.returncode):
            bad += 1
            if bad <= 3:
                keep = os.path.join(d, "bad%d.sp" % seed)
                open(keep, "w").write(gen(seed))
                print("MISMATCH seed", seed, keep)
    print("done", count, "bad", bad, "with a skip", skips)
    sys.exit(1 if bad else 0)

main()
