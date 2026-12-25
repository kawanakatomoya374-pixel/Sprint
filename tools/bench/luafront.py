#!/usr/bin/env python3
"""The Lua programs of tools/bench/luafront under `sprint lua` and under LuaJIT, one table: wall time each (the smallest of N runs), their
ratio (below 1: Sprint is faster), and whether both print the same.

usage: luafront.py [-n RUNS] [--sprint BIN] [--luajit BIN] [NAME ...]"""
import argparse, glob, math, os, subprocess, sys, time

a = argparse.ArgumentParser()
a.add_argument("-n", type=int, default=7)
a.add_argument("--sprint", default="build/sprint")
a.add_argument("--luajit", default="luajit")
a.add_argument("names", nargs="*")
a = a.parse_args()
d = os.path.join(os.path.dirname(os.path.abspath(__file__)), "luafront")
names = a.names or sorted(os.path.basename(f)[:-4] for f in glob.glob(d + "/*.lua"))


def run(cmd):
    best, out = 1e9, b""
    for _ in range(a.n):
        t = time.perf_counter()
        r = subprocess.run(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
        best, out = min(best, time.perf_counter() - t), r.stdout
    return best, out


rows = []
for n in names:
    f = os.path.join(d, n + ".lua")
    ts, o1 = run([a.sprint, "lua", f])
    tl, o2 = run([a.luajit, f])
    rows.append((ts / tl, n, ts, tl, o1 == o2))
rows.sort(reverse=True)
for r, n, ts, tl, same in rows:
    print("%6.2f  %-16s %8.4f %8.4f %s" % (r, n, ts, tl, "" if same else " OUTPUT DIFFERS"))
if rows:
    print("geometric mean %.3f of %d programs, Sprint faster in %d" % (math.exp(sum(math.log(r[0]) for r in rows) / len(rows)), len(rows), sum(r[0] < 1 for r in rows)))
sys.exit(0)
