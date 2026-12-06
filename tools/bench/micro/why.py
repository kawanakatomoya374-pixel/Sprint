#!/usr/bin/env python3
"""Why is a loop not compiled?  Runs each micro (reduced trips) or bench file with the JIT debug env and prints, per program,
the region-JIT verdict and the trace-JIT rejection reasons; then a histogram of reasons.
usage: python3 tools/bench/micro/why.py [-s SPRINT] [--bench] [names...]     (run from the repository root)
  default: the micro suite (defs.py);  --bench: tools/bench/*.sp"""
import os, sys, re, subprocess, argparse, tempfile, glob, collections
here = os.path.dirname(os.path.abspath(__file__))
ap = argparse.ArgumentParser()
ap.add_argument("-s", default="build/sprint")
ap.add_argument("--bench", action="store_true")
ap.add_argument("-t", type=float, default=60.0)
ap.add_argument("names", nargs="*")
a = ap.parse_args()
env = dict(os.environ, SPRINT_JIT_STATS="1", SPRINT_JIT_DEBUG="1", SPRINT_TRACE_JIT_DEBUG="1")
progs = []
if a.bench:
    for f in sorted(glob.glob(os.path.join(here, "..", "*.sp"))):
        n = os.path.basename(f)[:-3]
        if not a.names or n in a.names: progs.append((n, f))
else:
    sys.argv = ["x"]
    src = open(os.path.join(here, "run.py")).read().split("tmp = tempfile.mkdtemp")[0]
    sys.path.insert(0, here)
    exec(src)
    tmp = tempfile.mkdtemp(prefix="why")
    for m in M:
        if a.names and m["name"] not in a.names: continue
        f = os.path.join(tmp, m["name"] + ".sp")
        open(f, "w").write(sp_src(m, max(m["n"] // 50, 2000)))
        progs.append((m["name"], f))
hist = collections.Counter()
for n, f in progs:
    try:
        p = subprocess.run([a.s, "run", "--allow-ffi", f], stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env, timeout=a.t)
    except subprocess.TimeoutExpired:
        print("%-20s TIMEOUT" % n); continue
    err = p.stderr.decode(errors="replace").split("\n")
    region = collections.Counter()
    trace = collections.Counter()
    ok = 0
    for l in err:
        mm = re.match(r"jit: (loop|func\w*) (\S+) @(\d+)(?:\.\.\d+)? (ok|failed: (.*))", l)
        if mm:
            if mm.group(4) == "ok" or mm.group(4).startswith("ok"): ok += 1
            else:
                r = mm.group(5) or mm.group(4); region[r] += 1; hist["region: " + r] += 1
            continue
        mm = re.match(r"trace-jit: path builder rejected \S+: (.*)", l)
        if mm: trace[mm.group(1)] += 1; hist["trace: " + mm.group(1)] += 1
    print("%-20s region ok=%d  %s | trace: %s" % (n, ok, "; ".join("%s x%d" % kv for kv in region.most_common(3)) or "-",
          "; ".join("%s x%d" % kv for kv in trace.most_common(3)) or "-"))
print()
for k, v in hist.most_common(40): print("%5d  %s" % (v, k))
