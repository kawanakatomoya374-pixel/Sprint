#!/usr/bin/env python3
"""Per-operation cost of Sprint vs LuaJIT: ns per loop trip (the empty loop's cost is shown, not subtracted), ratio, and
optionally Sprint's instructions per trip (callgrind).  Worst ratio first.
usage: python3 tools/bench/micro/run.py [-n RUNS] [-s SPRINT] [--lj luajit] [--instr] [--json F] [--group G] [names...]
(run from the repository root)"""
import os, sys, subprocess, time, math, argparse, tempfile, re
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
from defs import M
ap = argparse.ArgumentParser()
ap.add_argument("-n", type=int, default=3)
ap.add_argument("-s", default="build/sprint")
ap.add_argument("--lj", default="luajit")
ap.add_argument("--instr", action="store_true", help="also count Sprint instructions per trip with callgrind (n/50 trips)")
ap.add_argument("--nojit", action="store_true", help="time Sprint with --no-jit too")
ap.add_argument("--json")
ap.add_argument("--group")
ap.add_argument("-t", type=float, default=60.0)
ap.add_argument("names", nargs="*")
a = ap.parse_args()
def ind(s, k): return "\n".join((" " * k + l) if l else l for l in s.split("\n"))
def sp_src(m, n):
    s = "import math\n" + m["sp_defs"] + "\nfunc main():\n"
    if m["sp_setup"]: s += ind(m["sp_setup"], 4) + "\n"
    s += "    let acc = 0\n    for i in range(%d):\n" % n + ind(m["sp_body"], 8) + "\n    return acc\nprint(math.floor(main()))\n"
    return s
def lua_src(m, n):
    return (m["lua_defs"] + "\nlocal function main()\n" + m["lua_setup"] + "\nlocal acc = 0\nfor i = 0, %d do\n" % (n - 1) + m["lua_body"] +
            "\nend\nreturn acc\nend\nprint(math.floor(main()))\n")
def same(x, y):
    xs, ys = x.split(), y.split()
    if len(xs) != len(ys): return False
    for p, q in zip(xs, ys):
        if p == q: continue
        try: u, v = float(p), float(q)
        except ValueError: return False
        if abs(u - v) > 1e-6 * max(abs(u), abs(v), 1.0): return False
    return True
def run(cmd):
    best, out = None, ""
    for _ in range(a.n):
        t0 = time.time()
        try: p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=a.t)
        except subprocess.TimeoutExpired: return None, "TIMEOUT"
        dt = time.time() - t0
        if p.returncode != 0: return None, "ERR " + p.stderr.decode(errors="replace").strip().split("\n")[0][:100]
        if best is None or dt < best: best = dt
        out = p.stdout.decode(errors="replace")
    return best, " ".join(out.split())
def instrs(sp):
    p = subprocess.run(["valgrind", "--tool=callgrind", "--callgrind-out-file=/dev/null", a.s, "run", sp], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    mm = re.search(r"Collected : (\d+)", p.stderr.decode())
    return int(mm.group(1)) if mm else None
tmp = tempfile.mkdtemp(prefix="micro")
rows = []
sel = [m for m in M if (not a.names or m["name"] in a.names) and (not a.group or m["group"] == a.group)]
for m in sel:
    n = m["n"]
    sp = os.path.join(tmp, m["name"] + ".sp"); lu = os.path.join(tmp, m["name"] + ".lua")
    open(sp, "w").write(sp_src(m, n)); open(lu, "w").write(lua_src(m, n))
    ts, os_ = run([a.s, "run", sp])
    tl, ol = run([a.lj, lu])
    tn = None
    if a.nojit: tn, _ = run([a.s, "run", "--no-jit", sp])
    ins = None
    if a.instr and ts is not None:
        n2 = max(n // 50, 1000)
        sp2 = os.path.join(tmp, m["name"] + ".s.sp"); open(sp2, "w").write(sp_src(m, n2))
        sp3 = os.path.join(tmp, m["name"] + ".0.sp"); open(sp3, "w").write(sp_src(m, 1))
        i2, i0 = instrs(sp2), instrs(sp3)
        ins = (i2 - i0) / (n2 - 1) if i2 and i0 else None
    ok = "ok" if ts is not None and tl is not None and same(os_, ol) else (os_ if ts is None else (ol if tl is None else "DIFF %s | %s" % (os_[:30], ol[:30])))
    rows.append(dict(name=m["name"], group=m["group"], n=n, sp_ns=ts / n * 1e9 if ts else None, lj_ns=tl / n * 1e9 if tl else None,
                     nojit_ns=tn / n * 1e9 if tn else None, instr=ins, ok=ok))
def ratio(r): return r["sp_ns"] / r["lj_ns"] if r["sp_ns"] and r["lj_ns"] else 0
rows.sort(key=lambda r: -ratio(r))
print("%-20s %-9s %9s %9s %7s %9s %8s  %s" % ("micro", "group", "sprint_ns", "luajit_ns", "ratio", "nojit_ns", "instr", ""))
for r in rows:
    print("%-20s %-9s %9s %9s %7.2f %9s %8s  %s" % (r["name"], r["group"], "%.2f" % r["sp_ns"] if r["sp_ns"] else "-", "%.2f" % r["lj_ns"] if r["lj_ns"] else "-",
          ratio(r), "%.2f" % r["nojit_ns"] if r["nojit_ns"] else "-", "%.1f" % r["instr"] if r["instr"] else "-", r["ok"]))
good = [r for r in rows if r["ok"] == "ok" and ratio(r) > 0]
if good:
    g = math.exp(sum(math.log(max(ratio(r), 1e-3)) for r in good) / len(good))
    print("micros %d  geomean ratio %.3f  (<=1.1: %d  1.1-2: %d  >2: %d)  failed: %d" % (len(good), g, sum(ratio(r) <= 1.1 for r in good),
          sum(1.1 < ratio(r) <= 2 for r in good), sum(ratio(r) > 2 for r in good), len(rows) - len(good)))
if a.json:
    import json; json.dump(rows, open(a.json, "w"), indent=1)
