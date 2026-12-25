#!/usr/bin/env python3
# luafuzz.py SPRINT LUAJIT COUNT [SEED]: random Lua loops over tables, classes and lists, `sprint lua` against LuaJIT; prints the programs that differ
import os, random, subprocess, sys, tempfile

PRE = """local V = {} V.__index = V V.zero = 0
local function new(x, y) return setmetatable({x = x, y = y}, V) end
V.__add = function(a, b) if type(b) == "number" then return new(a.x + b, a.y) end if type(a) == "number" then return new(a + b.x, b.y) end return new((a.x + b.x) % 1000003, a.y - b.y) end   -- (below 2^53: Sprint's integers are exact beyond it)
V.__mul = function(a, k) if type(a) == "number" then a, k = k, a end return new(a.x * k % 1001, a.y * k % 77) end
function V:len() return self.x * 2 + self.y end
function V:set(x) self.x = x return self end
function V.pair(a) return a.x, a.y end
local W = setmetatable({}, {__index = V}) W.__index = W W.__add = V.__add W.__mul = V.__mul
function W:len() return self.x - self.y end
local function neww(x, y) local o = setmetatable({}, W) o.y = y o.x = x return o end
local function sum(a, b, c) return a + (b or 1) + (c or 2) end
local function num(v) if v ~= v or v > 1e7 or v < -1e7 then return 1 end return v end
local L, T, U = {}, {a = 1, b = 2.5, c = 3}, {}
for i = 1, 40 do L[i] = i * 3 % 17 U[i] = i % 5 == 0 and neww(i, 2) or new(i, i * 2) end
local K, D = {"a", "b", "c", "zz", "yy"}, {a = 1, b = 0, c = 2.5}
local function rest(a, ...) local t = {...} return a + #t + (t[1] or 0.5) end
local function count(...) return select("#", ...) end
local function many(...) return ... end
local F = {function(a) return a + 1 end, function(a, b) return a - (b or 2) end, function(a, ...) return a + select("#", ...) end, sum, rest, function() return 4 end}
local function app(f, ...) return f(...) end
local T0, acc, z0, z1 = {x = 1, y = 0.5}, 0, 0, {0, 0, 0}
local p, q, m, n, s = new(1, 2), neww(3, 4), 5, 0.5, "k"
"""

def nu(r, d=0):   # a number
    c = r.randrange(30 if d < 2 else 6)
    if c == 0: return str(r.choice([0, 1, 2, 3, 7, -4, 0.25, 10]))
    if c == 1: return r.choice("mni")
    if c == 2: return r.choice("pq") + "." + r.choice("xy")
    if c == 3: return "T." + r.choice("abc")
    if c == 4: return "L[i % 40 + 1]"
    if c == 5: return "U[i % 40 + 1]." + r.choice("xy")
    if c == 6: return "(%s %s %s)" % (nu(r, d + 1), r.choice("+-*"), nu(r, d + 1))
    if c == 7: return "%s:len()" % ob(r, d + 1, 1)
    if c == 8: return "sum(%s)" % ", ".join(nu(r, d + 1) for _ in range(r.randint(1, 3)))
    if c == 9: return "sum(V.pair(%s))" % ob(r, d + 1)
    if c == 10: return "(%s and %s or %s)" % (co(r, d + 1), nu(r, d + 1), nu(r, d + 1))
    if c == 11: return "(%s %% 7)" % nu(r, d + 1)
    if c == 12: return "({%s, %s})[%d]" % (nu(r, d + 1), nu(r, d + 1), r.randint(1, 2))
    if c == 13: return "math.floor(num(%s) / 3)" % nu(r, d + 1)
    if c == 14: return "bit.%s(math.floor(num(%s)), %d)" % (r.choice(["band", "bor", "bxor", "lshift", "rshift", "arshift", "rol"]), nu(r, d + 1), r.randint(0, 40))
    if c == 15: return "(p.zero + %s)" % nu(r, d + 1)
    if c == 17: return "(T[%s] or 3)" % ke(r)
    if c == 18: return "(D[%s] or %s)" % (ke(r), nu(r, d + 1))
    if c == 19: return "F[%s](%s)" % (r.choice(["i % 6 + 1", "1", "2", "3", "4", "5", "6", "i % 2 + 1", "i % 2 + 4"]), ", ".join(nu(r, d + 1) for _ in range(r.randint(1, 4))))
    if c == 20: return "rest(%s)" % ar(r, d)
    if c == 21: return "count(%s)" % ar(r, d)
    if c == 22: return "app(F[i %% %d + 1], %s)" % (r.randint(1, 6), ar(r, d))
    if c == 23: return "math.%s(%s)" % (r.choice(["max", "min"]), ar(r, d))
    if c == 24: return "bit.%s(%s)" % (r.choice(["band", "bor", "bxor"]), "math.floor(num(%s)), many(i, %d)" % (nu(r, d + 1), r.randint(0, 9)))
    if c == 25: return "(select(%d, %s) or 1)" % (r.randint(1, 2), ar(r, d))
    if c == 26: return r.choice(["acc", "z0", "z1[i % 3 + 1]"])
    if c == 27: return "p[%s]" % r.choice(["i % 2 == 0 and 'x' or 'y'", "'x'"])
    if c == 28: return "select(2, pcall(sum, %s))" % nu(r, d + 1)
    return "#s"

def ke(r): return r.choice(["K[i % 5 + 1]", "K[i % 3 + 1]", "K[i % 40 + 1] or 'a'", "K[1]", "'a'"])

def ar(r, d):   # an argument list that ends in several values, or not
    a = [nu(r, d + 1) for _ in range(r.randint(1, 2))]
    return ", ".join(a + r.choice([[], ["V.pair(p)"], ["many(1, 2, 3)"], ["many(%s)" % nu(r, d + 1)], ["many()"], ["unpack(z1)"]]))

def ob(r, d=0, par=0):   # an object
    c = r.randrange(7 if d < 2 else 3)
    if c == 0: return "p"
    if c == 1: return "q"
    if c == 2: return "U[i % 40 + 1]"
    if c == 3: return "%s(%s, %s)" % (r.choice(["new", "neww"]), nu(r, d + 1), nu(r, d + 1))
    if c == 4: return "(%s + %s)" % (ob(r, d + 1), ob(r, d + 1))
    if c == 5: return "(%s * %s)" % (ob(r, d + 1), nu(r, d + 1))
    return "(%s + %s)" % (nu(r, d + 1), ob(r, d + 1))

def co(r, d=0):
    c = r.randrange(6)
    if c == 0: return "i %% %d == %d" % (r.choice([2, 3, 7, 50]), r.randint(0, 1))
    if c == 1: return "%s %s %s" % (nu(r, d + 1), r.choice(["<", "<=", ">", "==", "~="]), nu(r, d + 1))
    if c == 2: return "%s %s %s" % (r.choice("pq"), r.choice(["==", "~="]), ob(r, 2))
    if c == 3: return "T.d" if r.random() < .5 else "not T.d"
    if c == 4: return "getmetatable(%s) == V" % ob(r, 2)
    return "i > %d" % r.randint(1, 250)

def st(r, d=0):
    c = r.randrange(30 if d < 2 else 9)
    if c == 0: return "m = num(%s)" % nu(r)
    if c == 1: return "n = num(%s)" % nu(r)
    if c == 2: return "%s = %s" % (r.choice("pq"), ob(r))
    if c == 3: return "%s.%s = num(%s)" % (r.choice(["p", "q", "U[i % 40 + 1]"]), r.choice("xy"), nu(r))
    if c == 4: return "T.%s = num(%s)" % (r.choice("abc"), nu(r))
    if c == 5: return "L[%s] = num(%s)" % (r.choice(["i % 40 + 1", "(i * 7) % 40 + 1"]), nu(r))
    if c == 6: return "U[%s] = %s" % (r.choice(["i % 40 + 1", "(i + 1) % 40 + 1"]), ob(r))
    if c == 7: return "%s = %s:set(num(%s))" % (r.choice("pq"), ob(r, 1), nu(r))
    if c == 8: return "T.d = %s" % r.choice(["nil", "i", "p", "true", "false"])
    if c == 9: return "if %s then %s end" % (co(r), st(r, d + 1))
    if c == 10: return "if %s then %s else %s end" % (co(r), st(r, d + 1), st(r, d + 1))
    if c == 11: return "do local t = {x = %s, y = 1} t.z = %s m = num(t.x + t.z + t.y) %s end" % (nu(r, 1), nu(r, 1), r.choice(["", "T.e = t", "U[3].t = t", "t.x = 3 n = t.x"]))
    if c == 12: return "for j = 1, %d do m = num(m + L[j] * %s) end" % (r.randint(1, 5), r.choice(["j", "n", "p.x"]))
    if c == 13: return "for k, v in ipairs({%s, %s}) do n = num(n + v * k) end" % (nu(r, 1), nu(r, 1))
    if c == 14: return "D[%s] = %s" % (ke(r), r.choice(["nil", "num(%s)" % nu(r)]))
    if c == 15: return "D[%s] = num((D[%s] or 0) + %s)" % (ke(r), ke(r), nu(r, 1))
    if c == 16: return "T[K[i %% 3 + 1]] = num(%s) m = T.%s" % (nu(r, 1), r.choice("abc"))
    if c == 17: return "for _, v in ipairs(L) do acc = num(acc + v * %s) end" % r.choice(["1", "n", "0.5"])
    if c == 18: return "for k, v in pairs(%s) do acc = num(acc + v) end" % r.choice(["T0", "z1", "L"])
    if c == 19: return "z0 = num(z0 + %s)" % nu(r, 1)
    if c == 20: return "z1[i %% 3 + 1] = num(z1[i %% 3 + 1] + %s)" % nu(r, 1)
    if c == 21: return "do local a, b, c = V.pair(%s) m = num(a + (b or 3) + (c or 4)) end" % ob(r, 1)
    if c == 22: return "for a = 1, 3 do for b = 1, 4 do z1[a] = num(z1[a] * 0.5 + L[a * 4 + b]) end end"
    if c == 23: return "s = #s > 9 and 'k' or s .. K[i % 3 + 1]"
    if c == 24: return "L[i %% 40 + 1] = num((%s) %% %s) U[i %% 40 + 1] = new(i, 2)" % (nu(r, 1), r.choice(["7", "2.5", "-3", "0.75"]))
    if c == 25: return "do local v = %s[%s] if v then n = num(n + v) else m = num(m + 1) end end" % (r.choice(["D", "T"]), ke(r))
    if c == 26: return "if %s == %s then acc = num(acc + 1) else n = num(n + 0.5) end" % (r.choice(["p", "L[i % 40 + 1]", "K[i % 3 + 1]", "z1[i % 3 + 1]", "i % 4", "m", "s"]), r.choice(["q", "p", "L[i % 7 + 1]", "K[i % 4 + 1]", "z1[1]", "D.c", "m", "n", "s"]))
    if c == 27: return "do local h = (i %% 20 + 1) %s z1[2] = num(L[h] or 0.5) L[h] = num(L[h + 1] or i) end" % r.choice(["/ 2 * 2", "* 2 / 4", "+ 0.0", "/ 1"])
    if c == 28: return "acc = num(acc + (i / %s) %% %s)" % (r.choice(["2", "0.5", "-1", "3"]), r.choice(["2", "8", "5", "2.0", "-4"]))
    return "p, q = q, p"

def prog(seed):
    r = random.Random(seed)
    out = [PRE]
    for _ in range(r.randint(1, 2)):
        body = "\n  ".join(st(r) for _ in range(r.randint(2, 6)))
        out.append("for i = 1, %d do\n  %s\n  p.x = num(p.x) p.y = num(p.y) q.x = num(q.x) q.y = num(q.y)\nend" % (r.choice([60, 200, 500]), body))
    out.append("""local h = 0
local function f(v) return string.format("%.10g", v + 0) end   -- + 0: -0 and 0 are the same here
for i = 1, 40 do h = (h * 3 + num(L[i]) + num(U[i].x) + num(U[i].y)) % 100003 end
for i = 1, 5 do h = (h * 3 + num(D[K[i]] or 7)) % 100003 end
print(f(acc), f(z0), f(z1[1]), f(z1[2]), f(z1[3]), s, f(m), f(n), f(p.x), f(p.y), f(q.x), f(q.y), f(T.a), f(T.b), f(T.c), type(T.d), f(h), getmetatable(p) == V, getmetatable(q) == W)
""")
    return "\n".join(out)

def run(cmd, env=None):
    try: x = subprocess.run(cmd, capture_output=True, text=True, timeout=30, env=env)
    except subprocess.TimeoutExpired: return "timeout"
    return x.stdout if x.returncode == 0 else "failed " + str(x.returncode) + (x.stdout if x.returncode > 0 else "")

def main():
    sprint, luajit, count = sys.argv[1], sys.argv[2], int(sys.argv[3])
    seed = int(sys.argv[4]) if len(sys.argv) > 4 else 1
    bad = errs = 0
    with tempfile.TemporaryDirectory() as d:
        f = os.path.join(d, "p.lua")
        for s in range(seed, seed + count):
            with open(f, "w") as o: o.write(prog(s))
            want = run([luajit, "-joff", f])
            if want.startswith("failed"): errs += 1
            for e in ({"SPRINT_GC_VERIFY": "1", "SPRINT_GC_NURSERY_KB": "64"}, {"SPRINT_JIT_THRESHOLD": "1", "SPRINT_TRACE_MIN_ITERS": "1"}, {"SPRINT_GC_VERIFY": "1", "SPRINT_JIT_THRESHOLD": "1", "SPRINT_TRACE_MIN_ITERS": "1", "SPRINT_GC_NURSERY_KB": "4"}):
                got = run([sprint, "lua", f], dict(os.environ, **e))
                if got != want:
                    bad += 1
                    print("DIFF seed", s, e, "\n want", want.strip(), "\n got ", got.strip(), flush=True)
                    break
    print("luafuzz: %d programs, %d differ, %d end in an error" % (count, bad, errs))
    return 1 if bad else 0

if __name__ == "__main__": sys.exit(main())
