#!/usr/bin/env python3
"""Named arguments of method calls: random classes and calls, run by the interpreter and under several JIT settings.
usage: jitfuzz_named.py SEED N SPRINT [REFERENCE]   (REFERENCE: another sprint binary whose output must be the same)"""
import os, random, subprocess, sys, tempfile
sd, N, B = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]
REF = sys.argv[4] if len(sys.argv) > 4 else None
P = os.path.join(tempfile.mkdtemp(prefix='jitfuzz_named'), 'p.sp')
LIT = ['1', '-2', '0.5', '-1.25', 'true', 'false', 'nil', '"s"', '"é"', '7', '100000']
NUM = ['1', '-2', '0.5', '-1.25', '7', '100000']
def params(r):
    ps, opt = [], False
    lits = NUM if r.random() < .7 else LIT
    for n in r.sample('abcdef', r.randint(1, 5)):
        opt = opt or r.random() < .5
        ps.append((n, (r.choice(lits) if r.random() < .95 else '[]') if opt else None))
    return ps
def sig(ps): return ''.join(', ' + n + ('' if d is None else ' = ' + d) for n, d in ps)
def body(ps, r):
    num = [n for n, d in ps if d is None or d in NUM]
    e = ' + '.join('%s * %d' % (n, i + 1) for i, n in enumerate(num)) or '1'
    if r.random() < .5: return '        self.t += %s\n' % e
    return '        self.t += %s\n        return [%s]\n' % (e, ', '.join(n for n, _ in ps))
def call(ps, r):
    out, seen = [], False
    for n, d in ps:
        if d is not None and r.random() < .5: seen = True; continue
        seen = seen or r.random() < .4
        v = r.choice(['i', 'i % 3', '2', '0.5', 'i * 2'])
        out.append((n + ' = ' if seen else '') + v)
    if r.random() < .06: out.append('zz = 1')
    if r.random() < .06 and out and '=' in out[-1]: out.append(out[-1])
    if r.random() < .08:
        k = [x for x in out if '=' in x]; r.shuffle(k); out = [x for x in out if '=' not in x] + k
    return ', '.join(out)
def prog(r):
    a, b = params(r), params(r)
    s = 'class A:\n    let t = 0\n    func m(self%s):\n%s    func w(self%s):\n%s' % (sig(a), body(a, r), sig(b), body(b, r))
    s += 'class S extends A:\n    let u = 1\n'
    if r.random() < .5:
        o = a if r.random() < .5 else params(r)
        s += '    override func m(self%s):\n%s' % (sig(o), body(o, r))
    s += 'let T = {t: 0, m: (%s) => %s}\n' % (sig(a)[2:], a[0][0])
    objs = r.choice([['A()'], ['A()'], ['S()'], ['A()', 'S()'], ['A()', 'T']])
    s += 'func go(xs, n):\n    let c = 0\n    for i in range(n):\n        let x = xs[i % len(xs)]\n'
    if r.random() < .5: s = s.replace('        let x = xs[i % len(xs)]\n', '').replace('    let c = 0\n', '    let c = 0\n    let x = xs[0]\n')
    for _ in range(r.randint(1, 3)):
        k = r.random()
        if k < .6: s += '        x.m(%s)\n' % call(a, r)
        elif k < .8: s += '        c = x.m(%s)\n' % call(a, r)
        else: s += '        x.w(%s)\n' % call(b, r)
    s += '    return [c, xs[0].t]\n'
    s += 'try:\n    print(go([%s], %d))\ncatch e:\n    print(e.kind, e.message)\n' % (', '.join(objs), r.choice([5, 300, 3000]))
    return s
def run(b, args, **env):
    p = subprocess.run([b, 'run', '--deterministic'] + args + [P], capture_output=True, text=True, env=dict(os.environ, **env), timeout=30)
    return p.returncode, p.stdout
for k in range(sd, sd + N):
    src = prog(random.Random(k))
    with open(P, 'w') as f: f.write(src)
    want = run(B, ['--no-jit'])
    got = [run(B, []), run(B, [], SPRINT_JIT_THRESHOLD='1'), run(B, [], SPRINT_JIT_POLY='1'), run(B, [], SPRINT_TRACE_JIT='0')]
    if REF: got.append(run(REF, ['--no-jit']))
    if any(g != want for g in got):
        print('MISMATCH seed', k, want, got); print(src); sys.exit(1)
print('named: %d programs ok' % N)
