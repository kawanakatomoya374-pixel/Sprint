#!/usr/bin/env python3
"""The C benchmarks in c/: LPCC against gcc -O2 and others.

usage: python3 lpcc/tests/bench/run.py [-i] [-c "gcc gcc1 tcc lpcc lpcc2 PATH"] [names...]
  time in ms, start of the program included (best of 5, one program at a time), or with -i instructions in millions (valgrind)
  -c  compilers to compare, the first is the reference: gcc (-O2), gcc1 (-O1), tcc, lpcc (build/lpcc), lpcc2 (-O2), lpcc0 (-O0), or the path of another lpcc
A program whose output differs from the reference's is reported.
"""
import concurrent.futures as F
import glob
import math
import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
LPCC = os.path.join(HERE, '..', '..', '..', 'build', 'lpcc')
KNOWN = {'gcc': ['gcc', '-O2', '-w'], 'gcc1': ['gcc', '-O1', '-w'], 'tcc': ['tcc', '-w'], 'lpcc': [LPCC], 'lpcc2': [LPCC, '-O2'], 'lpcc0': [LPCC, '-O0']}


def main():
    a = sys.argv[1:]
    count = '-i' in a
    if count:
        a.remove('-i')
    cs = ['gcc', 'tcc', 'lpcc'] if shutil.which('tcc') else ['gcc', 'lpcc']
    if '-c' in a:
        k = a.index('-c')
        cs = a[k + 1].split()
        del a[k:k + 2]
    names = a or sorted(os.path.basename(f)[:-2] for f in glob.glob(HERE + '/c/*.c'))
    with tempfile.TemporaryDirectory() as tmp:
        def binary(c, n):
            return os.path.join(tmp, '%s.%d' % (n, cs.index(c)))

        def build(n):
            ref, bad = None, []
            for c in cs:
                r = subprocess.run(KNOWN.get(c, [c]) + ['%s/c/%s.c' % (HERE, n), '-o', binary(c, n)] + (['-lm'] if c in ('gcc', 'gcc1', 'tcc') else []), capture_output=True, text=True)
                if r.returncode:
                    sys.exit('%s: %s cannot build it: %s' % (n, c, (r.stdout + r.stderr)[:300]))
                p = subprocess.run([binary(c, n)], capture_output=True)
                if ref is None:
                    ref = (p.returncode, p.stdout)
                elif ref != (p.returncode, p.stdout):
                    bad.append('%s: %s gives a different result' % (n, c))
            return bad

        def instructions(t):
            e = subprocess.run(['valgrind', '--tool=callgrind', '--callgrind-out-file=/dev/null', binary(t[1], t[0])], capture_output=True, text=True).stderr
            return next((int(x.split()[-1]) for x in e.splitlines() if 'Collected' in x), 0) / 1e6

        def ms(t):
            best = 1e9
            for _ in range(5):
                s = time.perf_counter()
                subprocess.run([binary(t[1], t[0])], stdout=subprocess.DEVNULL)
                best = min(best, time.perf_counter() - s)
            return best * 1e3

        ex = F.ThreadPoolExecutor(os.cpu_count())
        bad = [x for b in ex.map(build, names) for x in b]
        jobs = [(n, c) for n in names for c in cs]
        res = dict(zip(jobs, ex.map(instructions, jobs) if count else [ms(j) for j in jobs]))
    lab = [os.path.basename(c)[:9] for c in cs]
    print('%-10s' % '', *['%9s' % x for x in lab], *['%8s' % ('x' + x[:7]) for x in lab[1:]])
    g = [0.0] * len(cs)
    for n in names:
        v = [res[n, c] for c in cs]
        g = [y + math.log(x / v[0]) for x, y in zip(v, g)]
        print('%-10s' % n, *['%9.1f' % x for x in v], *['%8.2f' % (x / v[0]) for x in v[1:]])
    print('%-10s' % 'geomean', *[' ' * 9 for _ in cs], *['%8.3f' % math.exp(x / len(names)) for x in g[1:]])
    print(*bad, sep='\n')
    return bool(bad)


sys.exit(main())
