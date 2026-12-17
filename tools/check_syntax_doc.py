#!/usr/bin/env python3
"""Runs every ```sprint block of docs/Sprint-Complete-Syntax.md as its own program and fails if one does not run.
usage: tools/check_syntax_doc.py [DOC]   (SPRINT=build/sprint)"""
import os, re, subprocess, sys, tempfile
doc = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "Sprint-Complete-Syntax.md")
sp = os.path.abspath(os.environ.get("SPRINT", "build/sprint"))
blocks = re.findall(r"```sprint\n(.*?)```", open(doc, encoding="utf-8").read(), re.S)
bad = 0
for i, b in enumerate(blocks, 1):
    with tempfile.NamedTemporaryFile("w", suffix=".sp", delete=False, dir=tempfile.mkdtemp()) as f: f.write(b); path = f.name
    r = subprocess.run([sp, "run", "--deterministic", path], capture_output=True, text=True, cwd=os.path.dirname(path))
    if r.returncode:
        bad += 1; print("FAIL block %d (line %d of the first lines: %r)\n%s" % (i, len(b.splitlines()), b.splitlines()[0], (r.stderr or r.stdout)[-500:]))
print("%d blocks, %d failed" % (len(blocks), bad))
sys.exit(1 if bad else 0)
