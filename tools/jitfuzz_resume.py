#!/usr/bin/env python3
"""Differential fuzzer for the points where compiled code hands an unfinished expression back to the interpreter: functions called many times
with arguments whose types change, whose expressions mix values already computed (calls, remainders, comparisons used as values) with values
still pending. Usage: jitfuzz_resume.py path/to/sprint COUNT [SEED]"""
import os, random, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

BIN, COUNT, SEED = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]) if len(sys.argv) > 3 else 1
HEAD = '''import math
let g = 3
class A:
    let v = 1
    let w = 0.5
    func init(self, v):
        self.v = v
    func m(self, x, y = 2):
        return x * y + self.v
    func q(self, x):
        return x == self.v
class B extends A:
    override func init(self, v):
        super.init(v % 5)
        self.w = v * 0.5
    override func m(self, x, y = 3):
        return super.m(x + 1, y - 1) + 1
func id(x):
    return x
func add(x, y):
    return x + y
'''

def program(seed):
    r = random.Random(seed)

    def num(d):
        k = r.random()
        if d <= 0 or k < .3:
            return r.choice(['a', 'b', 'i', 'n', str(r.randint(0, 9)), '1.5', 'g', 'o.v', 'o.w', 'xs[i % 8]', 't[i % 8]', 'd["k"]', 'c'])
        if k < .6:
            return '(%s %s %s)' % (num(d - 1), r.choice(['+', '-', '*', '%', '//', '/']), num(d - 1) if r.random() < .6 else str(r.randint(1, 7)))
        if k < .7:
            return r.choice(['id(%s)', 'math.sqrt(math.abs(%s))', 'math.abs(%s)', 'int(%s)', 'o.m(%s)']) % num(d - 1)
        if k < .8:
            return r.choice(['add(%s, %s)', 'o.m(%s, %s)', 'math.max(%s, %s)', 'p.m(%s, %s)']) % (num(d - 1), num(d - 1))
        if k < .9:
            return '(%s if %s else %s)' % (num(d - 1), cond(d - 1), num(d - 1))
        return r.choice(['len(xs)', '(i & 3)', '(i << 1)', 'len(d)', '-%s' % num(d - 1)])

    def cond(d):
        k = r.random()
        if k < .6:
            return '%s %s %s' % (num(d), r.choice(['==', '!=', '<', '<=', '>', '>=']), num(d) if r.random() < .5 else str(r.randint(0, 5)))
        if k < .7:
            return 'type(%s) == "%s"' % (num(0), r.choice(['int', 'float']))
        if k < .8:
            return 'o.q(%s)' % num(d)
        if k < .9:
            return '(%s %s %s)' % (cond(d - 1) if d > 0 else 'true', r.choice(['and', 'or']), cond(d - 1) if d > 0 else 'false')
        return 'not (%s)' % (cond(d - 1) if d > 0 else 'c == 0')

    out = [HEAD, 'func work(a, b, n, xs, t, o, p):', '    let c = 0', '    let d = {"k": 1}', '    let u = {}', '    let ys = [0, 0, 0, 0, 0, 0, 0, 0]']
    looping = r.random() < .7
    pad = '    '
    if looping:
        out.append('    for i in range(%s):' % r.choice(['n', '1, n + 1', 'n, 0, -1']))
        pad = '        '
    else:
        out.append('    let i = n')
    for _ in range(r.randint(1, 5)):
        e = r.choice([num, cond, cond])(2)
        k = r.random()
        if k < .2: out.append(pad + 't[%s] = %s' % (r.choice(['i % 8', 'i % 8', 'i']), e))
        elif k < .35: out.append(pad + 'xs[i % 8] = ' + e)
        elif k < .5: out.append(pad + 'ys[i %% 8] = %s' % e)
        elif k < .6: out.append(pad + 'u[i] = %s' % e)
        elif k < .7: out.append(pad + 'd["k"] = %s' % num(2))
        elif k < .8: out.append(pad + 'o.%s = %s' % (r.choice('vw'), num(2)))
        elif k < .9: out.append(pad + 'if %s:\n%s    c = c + 1' % (cond(1), pad))
        else: out.append(pad + 'let z = [%s, %s]\n%sys[0] = z[%d]' % (e, num(1), pad, r.randint(0, 1)))
    out.append('    return [c, d, u, ys]')
    vals = ['1', '2', '7', '0', '2.5', '0.0', '-3', '4611686018427387904', 'true']
    calls = [(r.choice(vals[:4]), r.choice(vals[:4])) for _ in range(2)] + [(r.choice(vals), r.choice(vals)) for _ in range(3)]
    out.append('func main():')
    for k, (a, b) in enumerate(calls):
        out.append('''    for k in range(%d):
        let xs = [%s for z in range(8)]
        let t = {}
        for j in range(8):
            t[j] = %s
        let o = %s(k %% 4)
        try:
            let q = work(%s, %s, k %% 9, xs, t, o, B(2))
            if k > %d:
                print(q, xs, t, o.v, o.w)
        catch e:
            if k > %d:
                print(e)''' % ((n := r.choice([3, 90, 300])), r.choice(['1', '2', '0.5']), r.choice(['j', 'j * 0.5', '3']), r.choice('AAB'), a, b, n - 6, n - 6))
    out.append('main()')
    return '\n'.join(out) + '\n'

def run(args, path, **env):
    try:
        r = subprocess.run([BIN, 'run', *args, path], capture_output=True, timeout=30, env={**os.environ, **env})
        return r.returncode, r.stdout, r.stderr
    except subprocess.TimeoutExpired:
        return 'timeout'

def one(seed):
    path = os.path.join(TMP, 'resume%d.sp' % seed)
    with open(path, 'w') as f: f.write(program(seed))
    want = run(['--no-jit'], path)
    for env in ({}, {'SPRINT_JIT_THRESHOLD': '2'}, {'SPRINT_JIT_THRESHOLD': '3', 'SPRINT_TRACE_JIT': '0'}):
        if run([], path, **env) != want:
            print('MISMATCH seed', seed, env, path)
            return 1, 0
    os.remove(path)
    return 0, want[0] != 0

TMP = tempfile.mkdtemp(prefix='jitfuzz')
with ThreadPoolExecutor(os.cpu_count() or 1) as ex: res = list(ex.map(one, range(SEED * 100000, SEED * 100000 + COUNT)))
bad = sum(x[0] for x in res)
if not bad: os.rmdir(TMP)
print('done, mismatches: %d (programs that did not run: %d of %d)' % (bad, sum(x[1] for x in res), COUNT))
sys.exit(bad != 0)
