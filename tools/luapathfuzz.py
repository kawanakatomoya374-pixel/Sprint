#!/usr/bin/env python3
"""Loops with many paths, compared between Sprint and LuaJIT: the traces of one loop go on in one another where they part.
usage: luapathfuzz.py SPRINT LUAJIT COUNT SEED"""
import random, subprocess, sys, tempfile, os
from concurrent.futures import ThreadPoolExecutor

class Gen:
    def __init__(self, seed):
        self.r = random.Random(seed)
        r = self.r
        self.ints = ["i%d" % k for k in range(r.randint(1, 5))]
        self.flts = ["f%d" % k for k in range(r.randint(1, 5))]
        self.objs = ["o%d" % k for k in range(r.randint(1, 3))]
        self.tmp = 0
        self.scope = []          # locals of the iteration: (name, kind)
    def pick(self, kind):
        r = self.r
        own = [n for n, k in self.scope if k == kind]
        if own and r.random() < .5: return r.choice(own)
        return r.choice(self.ints if kind == "i" else self.flts)
    def iexp(self, d=0):
        r = self.r; c = r.randint(0, 10 if d < 2 else 4)
        if c <= 1: return self.pick("i")
        if c == 2: return str(r.randint(-9, 40))
        if c == 3: return "e.n"
        if c == 4: return "k"
        if c == 5: return "(%s %% %d)" % (self.iexp(d + 1), r.randint(2, 17))
        if c == 6: return "%s.n" % r.choice(self.objs)
        if c == 7: return "arr[%s %% 16 + 1]" % self.iexp(d + 1)
        if c == 8: return "math.floor(%s)" % self.fexp(d + 1)
        return "(%s %s %s)" % (self.iexp(d + 1), r.choice("+-+-"), self.iexp(d + 1))
    def fexp(self, d=0):
        r = self.r; c = r.randint(0, 9 if d < 2 else 3)
        if c <= 1: return self.pick("f")
        if c == 2: return r.choice(["0.5", "1.25", "-2.5", "3.75"])
        if c == 3: return "e.x"
        if c == 4: return "%s.x" % r.choice(self.objs)
        if c == 5: return "(%s * 0.5)" % self.fexp(d + 1)
        if c == 6: return "mix[%s %% 16 + 1]" % self.iexp(d + 1)
        return "(%s %s %s)" % (self.fexp(d + 1), r.choice("+-"), self.fexp(d + 1))
    def cond(self):
        r = self.r; c = r.randint(0, 8)
        if c <= 2: return "%s %% %d %s %d" % (self.iexp(1), r.randint(2, 9), r.choice(["==", "<", ">", "~="]), r.randint(0, 4))
        if c <= 4: return "%s %s %s" % (self.fexp(1), r.choice(["<", ">", "<=", ">="]), self.fexp(1))
        if c == 5: return "e.kind == '%s'" % r.choice("abc")
        if c == 6: return "e.on"
        if c == 7: return "not e.on"
        return "%s %s %s" % (self.iexp(1), r.choice(["<", ">", "==", "~="]), self.iexp(1))
    def stmt(self, ind, d):
        r = self.r; p = "  " * ind; c = r.randint(0, 15)
        if c <= 3 and d < 4:
            out = [p + "if %s then" % self.cond()] + self.block(ind + 1, d + 1)
            while r.random() < .3: out += [p + "elseif %s then" % self.cond()] + self.block(ind + 1, d + 1)
            if r.random() < .6: out += [p + "else"] + self.block(ind + 1, d + 1)
            return out + [p + "end"]
        if c <= 5:
            v = r.choice(self.ints); return [p + "%s = (%s) %% 1000003" % (v, self.iexp())]
        if c <= 7:
            v = r.choice(self.flts); return [p + "%s = cl(%s)" % (v, self.fexp())]
        if c == 8:
            self.tmp += 1; k = r.choice("if"); n = "t%d" % self.tmp
            s = p + "local %s = %s" % (n, self.iexp() if k == "i" else self.fexp()); self.scope.append((n, k)); return [s]
        if c == 9: return [p + "e.n = (%s) %% 1000003" % self.iexp()]
        if c == 10: return [p + "e.x = cl(%s)" % self.fexp()]
        if c == 11: return [p + "arr[%s %% 16 + 1] = (%s) %% 1009" % (self.iexp(1), self.iexp())]
        if c == 12: return [p + "%s = es[%s %% #es + 1]" % (r.choice(self.objs), self.iexp(1))]
        if c == 13: return [p + "%s = %s + e:val(%s)" % (r.choice(self.ints), "k", self.iexp(1))]
        if c == 14: return [p + "e.on = not e.on" if r.random() < .5 else p + "cnt = cnt + 1"]
        a, b = r.sample(self.ints, 2) if len(self.ints) > 1 and r.random() < .5 else (r.sample(self.flts, 2) if len(self.flts) > 1 else ("cnt", "cnt"))
        return [p + "%s, %s = %s, %s" % (a, b, b, a)]
    def block(self, ind, d):
        keep = len(self.scope); out = []
        for _ in range(self.r.randint(1, 4)): out += self.stmt(ind, d)
        del self.scope[keep:]
        return out
    def program(self):
        r = self.r; o = ["local floor = math.floor", "local function cl(v) if v > 1e6 or v < -1e6 then return v * 1e-7 end return v end", "local A, B = {}, {}", "A.__index = A  B.__index = B",
            "function A:val(q) return self.n + q %% %d end" % r.randint(2, 9), "function B:val(q) return self.n - q %% %d end" % r.randint(2, 9), "local cnt = 0", "local arr, mix, es = {}, {}, {}",
            "for i = 1, 16 do arr[i] = i * %d %% 23 ; mix[i] = i %% %d == 0 and i or i + 0.5 end" % (r.randint(3, 19), r.randint(2, 9)),
            "for i = 1, %d do es[i] = setmetatable({n = i, x = i * 0.75, kind = ('abc'):sub(i %% 3 + 1, i %% 3 + 1), on = i %% %d == 0}, i %% %d == 0 and A or B) end" % (r.randint(3, 40), r.randint(2, 4), r.randint(1, 4)),
            "local function run(m)"]
        o += ["  local %s = %d" % (n, r.randint(0, 30)) for n in self.ints] + ["  local %s = %s" % (n, r.choice(["0.5", "1.5", "7.25", "-3.5"])) for n in self.flts]
        o += ["  local %s = es[%d]" % (n, r.randint(1, 3)) for n in self.objs]
        o += [r.choice(["  for k = 1, m do\n    local e = es[k % #es + 1]", "  for k, e in ipairs(es) do", "  for q = 1, m do\n   for k = 1, #es do\n    local e = es[k]"])]
        nested = o[-1].count("do") == 2
        o += self.block(2, 0) + self.block(2, 0) + ["  end"] + (["  end"] if nested else [])
        o += ["  return " + ", ".join(self.ints + self.flts + [n + ".n" for n in self.objs]), "end"]
        o += ["for r = 1, 12 do", "  local t = {run(%d)}" % r.randint(200, 1500), "  for i = 1, #t do t[i] = string.format('%.10g', t[i]) end", "  print(table.concat(t, ' '), cnt)", "end",
              "local s = 0 for i = 1, 16 do s = s + arr[i] end print(s)", "for i = 1, #es do io.write(string.format('%.10g %.10g %s ', es[i].n, es[i].x, tostring(es[i].on))) end print()"]
        return "\n".join(o) + "\n"

def one(seed):
    src = Gen(seed).program()
    with tempfile.NamedTemporaryFile("w", suffix=".lua", delete=False) as f: f.write(src)
    try:
        out = []
        for cmd in ([sys.argv[2], f.name], [sys.argv[1], "lua", f.name]):
            try: q = subprocess.run(cmd, capture_output=True, timeout=20); out.append((q.returncode != 0, q.stdout if q.returncode == 0 else b""))
            except subprocess.TimeoutExpired: out.append(("timeout", b""))
        return seed, src, out[0] == out[1], out[0][0]
    finally: os.unlink(f.name)

if __name__ == "__main__":
    n, first = int(sys.argv[3]), int(sys.argv[4]); bad = err = 0
    with ThreadPoolExecutor(3) as ex:
        for seed, src, same, e in ex.map(one, range(first, first + n)):
            err += bool(e)
            if not same:
                bad += 1; name = "luapath_%d.lua" % seed
                with open(os.path.join(os.environ.get("OUT", "."), name), "w") as f: f.write(src)
                print("differs: seed", seed, "->", name)
    print("luapathfuzz: %d programs, %d differ, %d end in an error" % (n, bad, err)); sys.exit(bad != 0)
