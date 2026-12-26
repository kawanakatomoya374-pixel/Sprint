#!/usr/bin/env python3
"""Nanoseconds per call of the functions LÖVE games call most, in the real LÖVE and in Sprint.

usage: tools/bench/loveapi.py [path/to/sprint]      (needs love 11.5 and xvfb-run)"""
import os
import subprocess
import sys

here = os.path.dirname(os.path.abspath(__file__))
sprint = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "build/sprint")


def run(cmd):
    env = dict(os.environ, SDL_AUDIODRIVER="dummy", ALSOFT_DRIVERS="null", SPRINT_GPU="1")
    out = subprocess.run(["xvfb-run", "-a", *cmd, os.path.join(here, "loveapi")], env=env, capture_output=True, text=True, timeout=120).stdout
    rows = {}
    for line in out.splitlines():
        name, _, ns = line.rstrip().rpartition(" ")
        if ns.isdigit():
            rows[name.strip()] = int(ns)
    return rows


a, b = run(["love"]), run([sprint, "love"])
print(f"{'':20} {'LÖVE':>8} {'Sprint':>8}  ns per call")
for name in a:
    if name in b:
        print(f"{name:20} {a[name]:8} {b[name]:8}  x{b[name] / max(a[name], 1):.2f}")
