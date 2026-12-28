#!/usr/bin/env python3
"""The game-like benchmarks across several languages: wall time in ms (best of N), with and without a JIT.
usage: python3 tools/bench/langs.py [-n RUNS] [-s SPRINT] [names...]   (run from the repository root)
A runner that is not installed is left out.  An output that differs from Sprint's is marked with '!'."""
import os, sys, subprocess, time, shutil, argparse, math
ap = argparse.ArgumentParser()
ap.add_argument("-n", type=int, default=3)
ap.add_argument("-s", default="build/sprint")
ap.add_argument("names", nargs="*")
a = ap.parse_args()
d = os.path.dirname(os.path.abspath(__file__))
names = a.names or "fib loop sieve mandel nbody spectral fannkuch queens ecs particles richards".split()
JIT = [("sprint", [a.s, "run"], "", ".sp"), ("luajit", ["luajit"], "lua", ".lua"), ("node(V8)", ["node"], "js", ".js"), ("pypy3", ["pypy3"], "py", ".py")]
INTERP = [("sprint", [a.s, "run", "--no-jit"], "", ".sp"), ("luajit -joff", ["luajit", "-joff"], "lua", ".lua"), ("node jitless", ["node", "--jitless"], "js", ".js"),
          ("lua5.4", ["lua5.4"], "lua", ".lua"), ("cpython", ["python3"], "py", ".py")]
def same(x, y):
    xs, ys = x.split(), y.split()
    if len(xs) != len(ys): return False
    for p, q in zip(xs, ys):
        if p == q: continue
        try: u, v = float(p), float(q)
        except ValueError: return False
        if abs(u - v) > 1e-9 * max(abs(u), abs(v), 1.0): return False
    return True
def run(cmd):
    best, out = None, ""
    for _ in range(a.n):
        t0 = time.time()
        p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=600)
        dt = time.time() - t0
        if p.returncode != 0: return None, ""
        if best is None or dt < best: best = dt
        out = p.stdout.decode(errors="replace")
    return best, out
for title, runners in (("JIT", JIT), ("no JIT (interpreters)", INTERP)):
    have = [r for r in runners if shutil.which(r[1][0])]
    print("\n== %s: ms (ratio to sprint; above 1 = slower than sprint)" % title)
    print("%-10s" % "bench" + "".join("%17s" % r[0] for r in have))
    logs = [[] for _ in have]
    for n in names:
        line, ref = "%-10s" % n, None
        for k, (label, cmd, sub, ext) in enumerate(have):
            f = os.path.join(d, sub, n + ext)
            if ext == ".lua" and label.startswith("luajit") and os.path.exists(os.path.join(d, sub, n + ".luajit.lua")): f = os.path.join(d, sub, n + ".luajit.lua")
            if not os.path.exists(f): line += "%17s" % "-"; continue
            t, out = run(cmd + [f])
            if t is None: line += "%17s" % "FAIL"; continue
            if ref is None: ref = (t, out)
            ratio = t / ref[0]
            logs[k].append(math.log(ratio))
            line += "%10.0f (%4.2f)%s" % (t * 1000, ratio, " " if same(ref[1], out) else "!")
        print(line, flush=True)
    print("%-10s" % "geomean" + "".join("%17s" % ("%.2f" % math.exp(sum(l) / len(l)) if l else "-") for l in logs))
