#!/usr/bin/env python3
# luarunfuzz.py SPRINT LUAJIT COUNT [SEED]: random Lua loops that read and write lists by index (neighbours, ranges past the ends, lists that
# grow, shrink, get holes or other keys on the way), `sprint lua` against LuaJIT; prints the programs that differ. The length of a list with
# holes is not defined, so the programs do not ask for it, unless a fifth argument `len` is given: then LUAJIT has to be a command that runs
# Sprint's own interpreter (SPRINT_JIT=0 SPRINT_TRACE_JIT=0).
import os, random, re, subprocess, sys, tempfile

def nolen(s):
    s = re.sub(r"s = \(s \+ \(table\.remove\(\w\) or 0\)\) % 100003|table\.insert\(\w, 1, \d+\)", "s = s + 1", s)
    s = re.sub(r"#(\w) > 500", r"\1[501] ~= nil", s)
    return re.sub(r"#(\w)", "n", s)

def main():
    sprint, luajit, count = sys.argv[1], sys.argv[2], int(sys.argv[3])
    seed = int(sys.argv[4]) if len(sys.argv) > 4 else 1
    differ = 0
    with tempfile.TemporaryDirectory() as d:
        for n in range(count):
            src = program(random.Random(seed * 1000003 + n))
            if sys.argv[5:] != ["len"]: src = nolen(src)
            path = os.path.join(d, "p.lua")
            with open(path, "w") as f: f.write(src)
            res = []
            for cmd in ([sprint, "lua", path], [luajit, path]):
                try:
                    r = subprocess.run(cmd, capture_output=True, text=True, timeout=20)
                    res.append((r.returncode, r.stdout))
                except subprocess.TimeoutExpired: res.append((99, "timeout"))
            if res[0] != res[1]:
                differ += 1
                keep = os.path.join(tempfile.gettempdir(), "luarunfuzz_%d_%d.lua" % (seed, n))
                with open(keep, "w") as f: f.write(src)
                print("differs:", keep, res[0][0], res[1][0], flush=True)
    print("luarunfuzz: %d programs, %d differ" % (count, differ))

TABS = ["a", "b", "c"]
def off(r): return r.choice([0, 0, 0, 1, -1, 1, -1, 2, -2, 3, 7, -5])
def key(r, vs):
    v = r.choice(vs)
    o = off(r)
    k = v if o == 0 else "%s %s %d" % (v, "+" if o > 0 else "-", abs(o))
    x = r.random()
    if x < 0.08: return "n - %s" % v
    if x < 0.12 and len(vs) > 1: return "%s + %s" % (vs[0], vs[-1])
    if x < 0.16: return str(r.randint(0, 12))
    if x < 0.19: return "#%s" % r.choice(TABS)
    if x < 0.22: return "m"
    return k
def val(r, vs):
    x = r.random()
    if x < 0.55: return "(%s[%s] or %d)" % (r.choice(TABS), key(r, vs), r.randint(0, 9))
    if x < 0.7: return r.choice(vs)
    if x < 0.8: return "s"
    if x < 0.85: return "#%s" % r.choice(TABS)
    return str(r.randint(0, 50))
def cond(r, vs):
    x = r.random()
    if x < 0.5: return "%s %s %s" % (val(r, vs), r.choice(["<", "<=", ">", ">=", "==", "~="]), val(r, vs))
    if x < 0.7: return "%s[%s]" % (r.choice(TABS), key(r, vs))
    if x < 0.8: return "%s[%s] == nil" % (r.choice(TABS), key(r, vs))
    if x < 0.9: return "%s %% %d == %d" % (r.choice(vs), r.randint(2, 9), r.randint(0, 1))
    return "%s ~= %d" % (r.choice(vs), r.randint(0, 40))
def stmt(r, vs, depth, ind):
    pad = "  " * ind
    x = r.random()
    t = r.choice(TABS)
    if x < 0.07: return pad + r.choice(["o[%s] = {v = %s}", "o[%s] = {v = %s, w = 1}", "o[%s] = {%s, 2}"]) % (key(r, vs), val(r, vs)) + "\n"
    if x < 0.10: return pad + "o[%s] = o[%s]\n" % (key(r, vs), key(r, vs))
    if x < 0.12: return pad + "o[%s], o[%s] = o[%s], o[%s]\n" % tuple([key(r, vs), key(r, vs)][i] for i in (0, 1, 1, 0))
    if x < 0.17: return pad + "local e = o[%s] if e then s = (s + (e.v or e[1] or 2)) %% 100003 e.v = %s end\n" % (key(r, vs), r.choice(vs))
    if x < 0.32: return pad + "s = (s * %d + %s) %% 100003\n" % (r.randint(1, 5), val(r, vs))
    if x < 0.55: return pad + "%s[%s] = (%s + %s) %% 1009\n" % (t, key(r, vs), val(r, vs), val(r, vs))
    if x < 0.60:
        k, k2 = key(r, vs), key(r, vs)
        return pad + "%s[%s], %s[%s] = %s[%s], %s[%s]\n" % (t, k, t, k2, t, k2, t, k)
    if x < 0.75: return pad + "if %s then\n%s%send\n" % (cond(r, vs), body(r, vs, depth, ind + 1, 2), pad)
    if x < 0.80: return pad + "if %s then m = m + %d end\n" % (cond(r, vs), r.randint(1, 3))
    if x < 0.90:
        rare = r.choice(["%s == %d" % (vs[0], r.randint(1, 90)), "%s %% %d == 0" % (vs[0], r.randint(17, 60))])
        act = r.choice(["%s[%s] = nil" % (t, key(r, vs)), "%s.x = 1" % t, "%s[#%s + 1] = %d" % (t, t, r.randint(1, 9)), "%s[#%s] = nil" % (t, t),
                        "%s = %s" % (t, r.choice(TABS)), "%s[%d] = 3" % (t, r.randint(200, 900)), "s = (s + (table.remove(%s) or 0)) %% 100003" % t,
                        "%s = {4, 5, 6}" % t, "%s[%s] = 0.5" % (t, key(r, vs)), "table.insert(%s, 1, %d)" % (t, r.randint(1, 9)), "%s[%s] = true %s[%s] = 1" % (t, "m", t, "m"),
                        "m = 0", "o[%s] = nil" % key(r, vs), "o = {}", "o[%s] = 'str' o[%s] = nil" % ("m", "m"), "for q = #%s, 1, -1 do %s[q] = nil end" % (t, t)])
        return pad + "if %s then %s end\n" % (rare, act)
    if depth > 0:
        v = "ijk"[len(vs)] if len(vs) < 3 else "z"
        return pad + loop(r, vs, v, ind, depth - 1)
    return pad + "s = s + 1\n"
def body(r, vs, depth, ind, most): return "".join(stmt(r, vs, depth, ind) for _ in range(r.randint(1, most)))
def loop(r, vs, v, ind, depth):
    lo, hi = r.choice(["1", "1", "0", "2", "-3", "5"]), r.choice(["n", "n", "n - 1", "n + 3", "#%s" % r.choice(TABS), "90"])
    if vs: hi = r.choice([hi, "12", "8", vs[0], "n"]) if ind < 3 else "6"
    if r.random() < 0.3: lo, hi, st = hi, lo, r.choice(["-1", "-1", "-2"])
    else: st = r.choice(["1", "1", "1", "2", "3"])
    return "for %s = %s, %s, %s do\n%s%send\n" % (v, lo, hi, st, body(r, vs + [v], depth, ind + 1, 4 if not vs else 3), "  " * ind)
def program(r):
    s = "local s, m, n = 0, 1, %d\nlocal a, b, c = {}, {}, {}\n" % r.choice([40, 64, 100])
    for t in TABS: s += "for i = %d, %s do %s[i] = i * %d %% %d end\n" % (r.choice([1, 1, 1, 0, 2]), r.choice(["n", "n", "n + 5", "6"]), t, r.randint(1, 99), r.randint(3, 101))
    s += "local function chk(t) local x, c = 0, 0 for k, v in pairs(t) do c = c + 1 x = (x + (type(k) == 'number' and k * 31 or 7) * (type(v) == 'number' and v * 2 or 3)) % 1000003 end return c .. ':' .. x end\n"
    s += "local o = {} for i = %d, n do o[i] = {v = i * %d %% 13} end\n" % (r.choice([1, 1, 0]), r.randint(1, 12))
    s += "local ok, e = pcall(function()\nfor rep = 1, %d do\n" % r.choice([3, 6, 20])
    for _ in range(r.randint(1, 3)): s += "  " + loop(r, [], "i", 1, r.choice([0, 1, 1]))
    s += "  if #a > 500 then a = {1, 2, 3} end if #b > 500 then b = {1, 2, 3} end if #c > 500 then c = {3, 2, 1} end m = m % 50 s = s % 100003\nend end)\n"
    return s + "print(ok, s, m, chk(a), chk(b), chk(c))\nlocal x, y = 0, 0 for k, e in pairs(o) do y = y + 1 x = (x + k * 7 + (e.v or e[1] or 5) * 3) % 1000003 end print(y, x)\n"
main()
