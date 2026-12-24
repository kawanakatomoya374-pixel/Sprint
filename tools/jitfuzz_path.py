#!/usr/bin/env python3
"""Differential fuzzer for whole paths through a traced outer loop: short inner loops (fixed and changing numbers of turns, break, continue),
conditional updates without else, string comparisons, stores whose index or value is advanced later in the iteration, temporary objects,
arrays that change length or element type while the loop runs. Usage: jitfuzz_path.py path/to/sprint COUNT [SEED]"""
import os, random, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

BIN, COUNT, SEED = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]) if len(sys.argv) > 3 else 1
HEAD = '''class P:
    let x = 0
    let y = 0.5
    let r = nil
    func init(self, x, y):
        self.x = x
        self.y = y
    func moved(self, d):
        return P(self.x + d, self.y)
    func far(self, o):
        return self.x > o.x and self.y < o.y + 3.0
    func add(self, d):
        self.x += d
        return self.x
func low(a, k):
    return a & 7 if k > 2 else a % 5
'''

def program(seed):
    r = random.Random(seed)
    n = r.choice([40, 300, 900])
    ints = ['s', 't', 'k', 'i']
    flts, nobj = ['f', 'g'], [0]
    def ie(d=0):
        c = r.random()
        if d > 2 or c < .35: return r.choice(ints + [str(r.randint(-3, 9))])
        if c < .6: return '(%s %s %s)' % (ie(d + 1), r.choice(['+', '-', '&', '^', '|']), ie(d + 1))
        if c < .7: return '(%s %% %d)' % (ie(d + 1), r.randint(2, 9))
        if c < .85: return 'a[(%s) & 7]' % ie(d + 1)
        if c < .9: return 'p.x'
        if c < .95: return 'low(%s, %s)' % (ie(d + 1), ie(d + 1))
        return 'min2(%s, %s)' % (ie(d + 1), ie(d + 1))
    def fe(d=0):
        c = r.random()
        if d > 1 or c < .4: return r.choice(flts + [str(r.randint(-4, 8) * 0.25)])
        if c < .7: return '(%s %s %s)' % (fe(d + 1), r.choice('+-*'), fe(d + 1))
        if c < .85: return 'b[(%s) & 7]' % ie(2)
        if c < .92: return 'p.y'
        return 'to_float(%s)' % ie(2)
    def se(): return r.choice(['w[(%s) & 7]' % ie(2), '"cat"', '"do" .. "g"', 'w[i & 3]'])
    def cond():
        c = r.random()
        if c < .4: return '%s %s %s' % (ie(1), r.choice(['<', '>', '==', '!=', '<=', '>=']), ie(1))
        if c < .55: return '%s %s %s' % (fe(1), r.choice(['<', '>', '==', '!=']), fe(1))
        if c < .75: return '%s %s %s' % (se(), r.choice(['==', '!=', '<']), se())
        if c < .82: return 'p.far(q)'
        if c < .88: return 'fl[(%s) & 3]' % ie(2)
        if c < .94: return 'i %% %d == %d' % (r.choice([2, 3, 7, 50]), r.randint(0, 1))
        return '(%s %s %s)' % (cond(), r.choice(['and', 'or']), cond())
    def upd():
        c = r.random()
        if c < .3: return '%s %s= %s' % (r.choice('stk'), r.choice('+-'), r.choice([ie(2), str(r.randint(1, 5))]))
        if c < .4: return '%s = %s %% 1000' % (r.choice('stk'), ie())
        if c < .52: return '%s = %s * 0.5' % (r.choice('fg'), fe())
        if c < .68: return 'a[(%s) & 7] = %s & 255' % (ie(2), ie(1))
        if c < .78: return 'b[(%s) & 7] = %s * 0.25' % (ie(2), fe(1))
        if c < .84: return 'p.x = %s & 1023' % ie(1)
        if c < .88: return 'p.y = %s * 0.125' % fe(1)
        if c < .92: return 'w[(%s) & 7] = %s' % (ie(2), se())
        if c < .96: return 'a[(%s) & 7] += 1' % ie(2)
        return 's += p.add(1) & 3'
    def block(ind, depth):
        pad, out = '    ' * ind, []
        for _ in range(r.randint(1, 3 if depth else r.choice([1, 2, 5]))):
            c = r.random()
            if c < .45: out.append(pad + upd())
            elif c < .72:
                out.append(pad + 'if %s:' % cond())
                out += [pad + '    ' + upd() for _ in range(r.randint(1, 2))]
                if r.random() < .3: out += [pad + 'else:', pad + '    ' + upd()]
            elif c < .9 and depth < 2:
                v = 'jm'[depth]
                kind = r.random()
                if kind < .5: out.append(pad + 'for %s in range(%s):' % (v, r.choice(['3', '4', 'i % 4', '1, 4', '6, 0, -2', 'len(c3)'])))
                elif kind < .75: out.append(pad + 'for %s in %s:' % (v, r.choice(['c3', '[1, i, 3]', 'ls[i & 1]'])))
                else:
                    out += [pad + 'let %s = %s' % (v, r.choice(['3', 'i % 5'])), pad + 'while %s > 0:' % v, pad + '    %s -= 1' % v]
                out.append(pad + '    %s += %s' % (r.choice('stk'), v))
                if r.random() < .3: out += [pad + '    if %s:' % cond(), pad + '        ' + r.choice(['break', 'continue'])]
                out += block(ind + 1, depth + 1)
            elif c < .95:
                nobj[0] += 1
                v = 'o%d' % nobj[0]
                out += [pad + 'let %s = p.moved(%s)' % (v, r.choice(['1', 'i & 3'])), pad + 'if %s.far(q):' % v, pad + '    s += %s.x & 15' % v]
                if r.random() < .3: out += [pad + 'if i % 97 == 0:', pad + '    p = %s' % v]
            else: out += [pad + 'if i == %d:' % (n - r.randint(1, 30)), pad + '    ' + r.choice(['c3.append(9)', 'c3.pop()', 'a[2] = 7', 'w[1] = "x" .. i', 'ls[0] = [4]', 'fl[1] = not fl[1]'])]
        return out
    out = [HEAD + 'func run(n, lim):', '    let a = [i * 3 % 11 for i in range(8)]', '    let b = [i * 0.5 for i in range(8)]',
           '    let w = ["cat", "dog", "cow", "cat", "do" .. "g", "", "bird", "ca" .. "t"]', '    let fl = [true, false, false, true]', '    let c3 = [2, 5, 1]',
           '    let ls = [[1, 2], [3, 4, 5]]', '    let p = P(3, 0.5)', '    let q = P(200, 1.0)', '    let s = 0', '    let t = 1', '    let k = 2', '    let f = 0.5', '    let g = 1.0']
    out += ['    for i in range(n):' if r.random() < .7 else '    let i = -1\n    while i + 1 < n:\n        i += 1']
    out += block(2, 0)
    if r.random() < .35:   # stored, then advanced: the store is done at the end of the iteration and must see the value of its own place
        out += r.choice([['        p.x = k', '        k += 2'], ['        p.y = f', '        f += 0.25'], ['        a[i & 7] = t', '        t += 3'], ['        b[k & 7] = g', '        k += 1', '        g -= 0.5']])
    elif r.random() < .6: out += ['        s = s & 0xFFFFF', '        t = t & 0xFFFF', '        k = k % 100', '        if f > 1000.0 or f < -1000.0 or f != f:', '            f = 1.0', '        if g > 1000.0 or g < -1000.0 or g != g:', '            g = 0.0']
    out += ['    return [s, t, k, f, g, a, b, w, p.x, p.y, c3, fl, ls]', 'from math import min2', 'for z in range(%d):' % r.choice([1, 2, 6]),
            '    try:', '        print(run(%d + z, z))' % n, '    catch e:', '        print(e.kind, e.message)']
    src = '\n'.join(out) + '\n'
    return 'from math import min2\n' + src.replace('\nfrom math import min2\n', '\n')

def run(args, path, **env):
    try:
        x = subprocess.run([BIN, 'run', *args, path], capture_output=True, timeout=30, env={**os.environ, **env})
        return x.returncode, x.stdout, x.stderr
    except subprocess.TimeoutExpired:
        return 'timeout'

MODES = [{}, {'SPRINT_JIT_THRESHOLD': '1'}, {'SPRINT_JIT_THRESHOLD': '3', 'SPRINT_TRACE_MIN_ITERS': '0'}]
def one(seed):
    path = os.path.join(TMP, 'path%d.sp' % seed)
    with open(path, 'w') as f: f.write(program(seed))
    want = run(['--no-jit'], path)
    for env in MODES:
        if run([], path, **env) != want:
            print('MISMATCH seed', seed, env, path, flush=True)
            return 1, 0
    os.remove(path)
    return 0, want[0] != 0

TMP = tempfile.mkdtemp(prefix='jitfuzz')
with ThreadPoolExecutor(os.cpu_count() or 1) as ex: res = list(ex.map(one, range(SEED * 100000, SEED * 100000 + COUNT)))
bad = sum(x[0] for x in res)
if not bad: os.rmdir(TMP)
print('done, mismatches: %d (programs that did not run: %d of %d)' % (bad, sum(x[1] for x in res), COUNT))
sys.exit(bad != 0)
