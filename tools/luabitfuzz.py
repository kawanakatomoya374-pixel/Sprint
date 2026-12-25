#!/usr/bin/env python3
"""Random Lua loops of bit operations on a few loop-carried words (kept in locals, a list, compared, printed), `sprint lua` against LuaJIT.
usage: luabitfuzz.py SPRINT LUAJIT COUNT [SEED]   (prints and keeps the programs that differ)"""
import os, random, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
sprint, luajit, count = sys.argv[1], sys.argv[2], int(sys.argv[3])
seed = int(sys.argv[4]) if len(sys.argv) > 4 else 1

def expr(r, vs, d):
    if d == 0 or r.random() < .15:
        return r.choice(vs + ['i']) if r.random() < .85 else str(r.choice([0, 1, 5, 255, 65535, 0x7fffffff, 0xffffffff, -1, -7, 305419896]))
    k = r.random()
    a = expr(r, vs, d - 1)
    if k < .45: return '%s(%s, %s)' % (r.choice(['bxor', 'band', 'bor']), a, expr(r, vs, d - 1))
    if k < .85: return '%s(%s, %d)' % (r.choice(['lshift', 'rshift', 'arshift', 'rol', 'ror']), a, r.choice([0, 1, 2, 5, 7, 13, 16, 17, 24, 31]))
    if k < .92: return '%s(%s)' % (r.choice(['bnot', 'tobit', 'bswap']), a)
    return '(%s %s %s) %% %d' % (a, r.choice('+-'), expr(r, vs, d - 1), r.choice([1 << 32, 65536, 1000003, 97]))

def program(sd):
    r = random.Random(sd)
    vs = ['x', 'y', 'z'][:r.randint(1, 3)]
    body = []
    for _ in range(r.randint(1, 5)):
        k = r.random()
        v = r.choice(vs)
        if k < .6: body.append('%s = %s' % (v, expr(r, vs, r.randint(1, 4))))
        elif k < .7: body.append('t[i %% 16] = %s' % expr(r, vs, 2))
        elif k < .8: body.append('%s = bxor(%s, t[i %% 16] or 0)' % (v, v))
        elif k < .9: body.append('if %s %s %s then c = c + 1 %s end' % (expr(r, vs, 2), r.choice(['<', '<=', '==', '>']), expr(r, vs, 1), 'x = %s' % expr(r, vs, 2) if r.random() < .5 else ''))
        else: body.append('s = (s + %s) %% 1000003' % expr(r, vs, 2))
    init = ' '.join('local %s = %d' % (v, r.choice([1, 42, -5, 2463534242, 0, 123456789])) for v in vs)
    return ('local bxor, band, bor, lshift, rshift, arshift, rol, ror, bnot, tobit, bswap = bit.bxor, bit.band, bit.bor, bit.lshift, bit.rshift, bit.arshift, bit.rol, bit.ror, bit.bnot, bit.tobit, bit.bswap\n'
            'local t, c, s = {}, 0, 0\n%s\nfor i = 1, %d do\n  %s\nend\nprint(%s, c, s)\nlocal h = 0 for i = 0, 15 do h = (h * 31 + (t[i] or 3)) %% 1000003 end print(h)\n'
            % (init, r.choice([60, 300, 1000]), '\n  '.join(body), ', '.join(vs)))

def one(sd):
    src = program(sd)
    with tempfile.NamedTemporaryFile('w', suffix='.lua', delete=False) as f: f.write(src)
    try:
        a = subprocess.run(sprint.split() + ['lua', f.name], capture_output=True, text=True, timeout=30)
        b = subprocess.run([luajit, f.name], capture_output=True, text=True, timeout=30)
        return sd, src, a.stdout + a.stderr[:300], b.stdout + b.stderr[:300]
    finally: os.unlink(f.name)

bad = 0
with ThreadPoolExecutor(3) as ex:
    for sd, src, a, b in ex.map(one, range(seed * 1000000, seed * 1000000 + count)):
        if a == b: continue
        bad += 1
        keep = os.path.join(tempfile.gettempdir(), 'luabitfuzz_%d.lua' % sd)
        open(keep, 'w').write(src)
        if bad <= 5: print('---', keep, '\n' + a + 'LuaJIT:\n' + b)
print('luabitfuzz: %d programs, %d differ' % (count, bad))
