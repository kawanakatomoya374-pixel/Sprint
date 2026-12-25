#!/usr/bin/env python3
# luafuzz.py SPRINT LUAJIT COUNT [SEED]: random Lua loops over tables, classes and lists, `sprint lua` against LuaJIT; prints the programs that differ
import os, random, subprocess, sys, tempfile

PRE = """local V = {} V.__index = V V.zero = 0
local function new(x, y) return setmetatable({x = x, y = y}, V) end
V.__add = function(a, b) if type(b) == "number" then return new(a.x + b, a.y) end if type(a) == "number" then return new(a + b.x, b.y) end return new(a.x + b.x, a.y - b.y) end
V.__mul = function(a, k) if type(a) == "number" then a, k = k, a end return new(a.x * k % 1001, a.y * k % 77) end
function V:len() return self.x * 2 + self.y end
function V:set(x) self.x = x return self end
function V.pair(a) return a.x, a.y end
local W = setmetatable({}, {__index = V}) W.__index = W W.__add = V.__add W.__mul = V.__mul
function W:len() return self.x - self.y end
local function neww(x, y) local o = setmetatable({}, W) o.y = y o.x = x return o end
local function sum(a, b, c) return a + (b or 1) + (c or 2) end
local function num(v) if v ~= v or v > 1e9 or v < -1e9 then return 1 end return v end
local L, T, U = {}, {a = 1, b = 2.5, c = 3}, {}
for i = 1, 40 do L[i] = i * 3 % 17 U[i] = i % 5 == 0 and neww(i, 2) or new(i, i * 2) end
local p, q, m, n, s = new(1, 2), neww(3, 4), 5, 0.5, "k"
"""

def nu(r, d=0):   # a number
    c = r.randrange(17 if d < 2 else 6)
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
    return "#s"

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
    c = r.randrange(15 if d < 2 else 9)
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
print(f(m), f(n), f(p.x), f(p.y), f(q.x), f(q.y), f(T.a), f(T.b), f(T.c), type(T.d), f(h), getmetatable(p) == V, getmetatable(q) == W)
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
            for e in ({}, {"SPRINT_JIT_THRESHOLD": "1", "SPRINT_TRACE_MIN_ITERS": "1"}):
                got = run([sprint, "lua", f], dict(os.environ, **e))
                if got != want:
                    bad += 1
                    print("DIFF seed", s, e, "\n want", want.strip(), "\n got ", got.strip(), flush=True)
                    break
    print("luafuzz: %d programs, %d differ, %d end in an error" % (count, bad, errs))
    return 1 if bad else 0

if __name__ == "__main__": sys.exit(main())
