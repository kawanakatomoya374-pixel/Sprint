#!/usr/bin/env python3
"""Stand-alone parts may import only the hardware window and the standard library, and each other. Usage: check_deps.py FOLDER ALLOWED... (names of modules)"""
import os, re, sys
folder, allowed = sys.argv[1], set(sys.argv[2:])
mods = {f[:-3] for f in os.listdir(folder) if f.endswith(".sp")}
bad = []
for f in sorted(os.listdir(folder)):
    if not f.endswith(".sp"):
        continue
    for n, line in enumerate(open(os.path.join(folder, f)), 1):
        m = re.match(r"\s*import\s+([A-Za-z_][A-Za-z_0-9]*)", line)
        if m and m.group(1) not in allowed | mods:
            bad.append("%s/%s:%d imports %s (not allowed here)" % (folder, f, n, m.group(1)))
print("\n".join(bad) if bad else "check-deps: %s ok (%d files)" % (folder, len(mods)))
sys.exit(1 if bad else 0)
