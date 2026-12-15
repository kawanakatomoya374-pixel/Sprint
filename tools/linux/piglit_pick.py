#!/usr/bin/env python3
"""Picks the Piglit tests that exercise the display / buffer / GPU layers of SprintOS (EGL, dma-buf import/export, GLES2/3, framebuffer objects, sync objects)
and writes them as a list for sp-pgrun: one line per test, "name<TAB>binary<TAB>args". Needs the Debian/Ubuntu package `piglit`.
usage: piglit_pick.py OUT.list [BINDIR_OUT_LIST]   (the second file gets the binaries' host paths, one per line)"""
import re, subprocess, sys, os
out = sys.argv[1]
PICK = ["spec@egl", "spec@ext_image_dma_buf_import", "spec@!opengl es 2.0", "spec@!opengl es 3.0", "spec@khr_", "spec@arb_sync",
        "spec@ext_framebuffer_object", "spec@arb_framebuffer_object", "spec@oes_egl_image", "spec@oes_egl_sync"]
cmds = subprocess.run(["piglit", "print-cmd", "quick"], capture_output=True, text=True).stdout.splitlines()
root = "/usr/lib/x86_64-linux-gnu/piglit"
rows, bins = [], set()
for l in cmds:
    if " ::: " not in l: continue
    name, cmd = l.split(" ::: ", 1)
    if not any(name.startswith(p) for p in PICK): continue
    parts = cmd.split()
    b = os.path.normpath(os.path.join("/usr/share", parts[0])) if parts[0].startswith("..") else parts[0]
    if not b.startswith(root + "/bin/") or not os.path.exists(b): continue
    if any(a.endswith(".shader_test") or a.startswith("tests/") or a.endswith(".xml") for a in parts[1:]): continue   # needs data files
    rows.append("%s\t%s\t%s" % (name, os.path.basename(b), " ".join(parts[1:]))); bins.add(b)
# the first tests are the ones about buffers and displays: they matter most if the run is cut short
rows.sort(key=lambda r: (0 if r.startswith(("spec@egl", "spec@ext_image_dma_buf")) else 1, r))
open(out, "w").write("\n".join(rows) + "\n")
if len(sys.argv) > 2: open(sys.argv[2], "w").write("\n".join(sorted(bins)) + "\n")
print(len(rows), "tests,", len(bins), "binaries")
