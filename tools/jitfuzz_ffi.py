#!/usr/bin/env python3
"""Differential fuzzer for trace-JIT loops over several ffi arrays (register spilling, view-overlap guards, store forwarding):
random loop bodies run with the JIT on and off must leave the same arrays. Some views alias one buffer (ffi.cast at an offset).
usage: jitfuzz_ffi.py [count] [seed]  (SPRINT=path to the binary)"""
import os, random, subprocess, sys, tempfile
SPRINT = os.environ.get("SPRINT", "build/sprint")
def gen(rng):
    na = rng.randint(2, 6)
    names = "abcdefg"[:na]
    alias = rng.random() < 0.4
    lines = ["import ffi", "let N = 64"]
    if alias:
        lines += ["let buf = ffi.new(\"int32_t[?]\", N * 2)", "let a = ffi.cast(\"int32_t *\", buf)", "let b = ffi.cast(\"int32_t *\", buf + rng_off)".replace("rng_off", str(rng.randint(0, 3)))]
        rest = names[2:]
    else:
        rest = names
    for v in rest:
        lines.append("let %s = ffi.new(\"int32_t[?]\", N)" % v)
    lines.append("func run(%s, n):" % ", ".join(names))
    lines.append("    let s = 0")
    lines.append("    for r in range(300):")
    lines.append("        for i in range(n):")
    for _ in range(rng.randint(2, 7)):
        dst = rng.choice(names)
        def term():
            k = rng.random()
            if k < 0.6:
                return "%s[i + %d]" % (rng.choice(names), rng.randint(0, 2))
            if k < 0.8:
                return "i"
            return str(rng.randint(1, 9))
        expr = " ".join([term()] + sum([[rng.choice(["+", "-", "^"]), term()] for _ in range(rng.randint(0, 2))], []))
        lines.append("            %s[i + %d] = (%s) & 1023" % (dst, rng.randint(0, 1), expr))
    if rng.random() < 0.5:
        lines.append("            s += %s[i]" % rng.choice(names))
    lines.append("    return s")
    for v in names:
        lines.append("for i in range(N):\n    %s[i] = i * %d" % (v, rng.randint(1, 5)) if v in rest or not alias else "")
    lines.append("print(run(%s, 60))" % ", ".join(names))
    for v in names:
        lines.append("let t%s = 0\nfor i in range(N):\n    t%s += %s[i] * (i + 1)\nprint(t%s)" % (v, v, v, v))
    return "\n".join(l for l in lines if l) + "\n"
def run(path, extra):
    p = subprocess.run([SPRINT, "run"] + extra + ["--allow-ffi", path], capture_output=True, text=True, timeout=120)
    return p.returncode, p.stdout, p.stderr[:200]
def main():
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 100
    seed = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    bad = 0
    for k in range(count):
        rng = random.Random(seed * 100003 + k)
        src = gen(rng)
        with tempfile.NamedTemporaryFile("w", suffix=".sp", delete=False) as f:
            f.write(src)
        a = run(f.name, [])
        b = run(f.name, ["--no-jit"])
        if a[:2] != b[:2]:
            bad += 1
            print("MISMATCH case", k, f.name, a[2], b[2])
        else:
            os.unlink(f.name)
    print("done: %d cases, %d mismatches" % (count, bad))
    sys.exit(1 if bad else 0)
main()
