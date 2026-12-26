#!/usr/bin/env python3
"""Random Lua programs about functions with several results: sprint lua against luajit -joff.

  python3 tools/luaretfuzz.py build/sprint FIRSTSEED COUNT [luajit]

Functions return 0 to 6 values, hand on the results of others (tail calls), raise errors and recurse; callers take fewer or more values than there are,
into locals, captured locals, globals and fields, through pcall, coroutines, iterators, methods and metamethods, and those of library functions. A program that differs is kept."""
import os
import random
import subprocess
import sys
import tempfile

MODES = [{}, {"SPRINT_TRACE_JIT": "0"}, {"SPRINT_JIT": "0"}, {"SPRINT_JIT_THRESHOLD": "1", "SPRINT_GC_NURSERY_KB": "16"}]


class Gen:
    def __init__(self, seed):
        self.r = random.Random(seed)
        self.n = 0

    def expr(self, vs):
        r = self.r
        v = r.choice(vs)
        return r.choice([v, v, f"N({v})+{r.randint(1, 9)}", f"N({v})%{r.randint(2, 9)}", str(r.randint(-5, 50)), "nil", "false", f"'k'..N({v})%10",
                         f"{{{v}}}", f"N({v})*0.5", f"({v} or 3)", f"N({r.choice(vs)})-N({v})"])

    def rets(self, vs, k=None):
        k = self.r.choice([0, 1, 2, 2, 2, 3, 3, 4, 4, 5, 6]) if k is None else k
        return ",".join(self.expr(vs) for _ in range(k))

    def call(self, vs, fs):
        r = self.r
        f = r.choice(fs)
        a = f"{self.expr(vs)},{self.expr(vs)}"
        x = r.random()
        if x < 0.50: return f"{f}({a})"
        if x < 0.62:
            v = r.choice(vs)
            t = f"('ab'..N({v})%{r.choice([3, 1000])} ..'cab')"
            i = r.randint(-3, 4)
            return r.choice([f"string.find({t},{r.choice(['b', 'c', '7'])!r},{i},true)", f"string.find({t},'(%a)(%d)',{i})", f"{t}:find('(a)(b)()')", f"{t}:match('(%a+)(%d)')", f"{t}:match('((%a)(b))(%d)')",
                             f"{t}:match('%d+')", f"{t}:gsub('a','x')", f"{t}:gsub('%a',function(q) return q=='b' and N({v})%10 end)", f"string.gsub({t},'b',{{b='cc'}},1)", f"{t}:byte(1,{i})", f"{t}:byte({i},-1)",
                             f"string.byte({t},{i})", f"math.modf(N({v})/4)", f"math.frexp(N({v}))", f"unpack({{{self.rets(vs, 3)}}},1,{r.randint(0, 6)})", f"next({{{r.choice(['', v + ' or 4'])}}})",
                             f"pcall(string.find,{t},'b')", f"pcall(string.gsub,{t},'(')", f"pcall(error,{v})"])
        if x < 0.70: return f"pcall({f},{a})"
        if x < 0.76: return f"ob:{r.choice(['m1', 'm2'])}({a})"
        if x < 0.80: return f"mt({a})"
        if x < 0.84: return f"co{r.randint(1, 2)}({a})"
        if x < 0.88: return f"(function(p,q) return {self.rets(['p', 'q'] + vs)} end)({a})"
        if x < 0.92: return f"{f}({r.choice(fs)}({a}))"
        if x < 0.96: return f"select({r.randint(1, 3)},{f}({a}))"
        return f"tab[{r.randint(1, len(fs))}]({a})"

    def take(self, vs, fs):
        r = self.r
        k = r.choice([1, 2, 2, 2, 3, 3, 4, 5])
        c = self.call(vs, fs)
        x = r.random()
        if x < 0.6:
            names = [f"v{self.n + i}" for i in range(k)]
            self.n += k
            s = f"local {','.join(names)}={c} "
            if r.random() < 0.15: s += f"local h{self.n}=function() {names[0]}=N({names[0]})+1 return {','.join(names)} end add(h{self.n}()) "
            vs += names
            return s + f"add({','.join(r.sample(names, r.randint(1, k)))}) "
        if x < 0.75: return f"{','.join(r.sample(['g1', 'g2', 'g3', 'g4', 't.a', 't.b', 't[1]', 't[2]'] + vs[-2:], min(k, 4)))}={c} add(g1,g2,t.a,t[1]) "
        if x < 0.83: return f"add({c}) "
        if x < 0.88: return f"{c if c[0] != '(' else 'add(1)'} "
        if x < 0.92: return f"add(({c})) "
        if x < 0.96: return f"do local l={{{c}}} add(l[1],l[2],l[3]) end "
        return f"for w,z in it({r.randint(1, 6)}) do add(w,z,{c}) end "

    def func(self, name, fs):
        r = self.r
        vs = ["a", "b"]
        s = f"function {name}(a,b) dep=dep+1 if dep>40 then dep=dep-1 return {self.rets(['1', '2'])} end "
        if fs:
            for _ in range(r.randint(0, 2)): s += self.take(vs, fs)
        if r.random() < 0.15: s += f"if N(a)%{r.randint(5, 19)}==3 then dep=dep-1 error({r.choice(['{a}', chr(39) + 'bad' + chr(39)])},0) end "
        for _ in range(r.randint(0, 2)): s += f"if N({r.choice(vs)})%{r.randint(2, 5)}=={r.randint(0, 1)} then dep=dep-1 return {self.rets(vs) if not fs or r.random() < 0.6 else self.call(vs, fs)} end "
        s += "dep=dep-1 "
        return s + (f"return {self.rets(vs)}" if not fs or r.random() < 0.6 else f"return {self.call(vs, fs)}") + " end\n"

    def program(self):
        r = self.r
        s = ("local s,dep,cnt=0,0,0 g1,g2,g3,g4=0,0,0,0 local t={}\n"
             "local function N(x) if type(x)=='number' then return x%100003 elseif type(x)=='string' then return #x elseif type(x)=='table' then return 7 elseif x then return 2 end return 1 end\n"
             "local function add(...) cnt=cnt+1 for i=1,select('#',...) do local v=select(i,...) if v~=nil then s=(s*3+N(v))%1000003 end end end\n"
             "local function it(n) return function(q,i) if i<n then return i+1,i*2 end end,nil,0 end\n")
        fs = []
        names = [f"f{i}" for i in range(r.randint(3, 7))]
        s += f"local {','.join(names)}\nlocal ob={{}} local mt=setmetatable({{}},{{__call=function(_,a,b) return {self.rets(['a', 'b'])} end}})\n"
        s += f"function ob:m1(a,b) return {self.rets(['a', 'b'])} end function ob:m2(a,b) return self:m1(b,a) end\n"
        for i in (1, 2):
            s += f"local co{i}=coroutine.wrap(function(a,b) while true do a,b=coroutine.yield({self.rets(['a', 'b'])}) local c,d=coroutine.yield({self.rets(['a', 'b'])}) add(c,d) end end)\n"
        s += "local tab={}\n"
        for n in names:
            s += self.func(n, fs) + f"tab[#tab+1]={n}\n"
            fs.append(n)
        for _ in range(r.randint(1, 3)):
            body = "".join(self.take(["i", "g1"], fs) for _ in range(r.randint(1, 4)))
            loop = f"for i=1,{r.choice([20, 90, 200])} do dep=0 {body}end"
            s += r.choice([f"do local ok,e,c=pcall(function() {loop} return s,cnt end) print(ok,type(e)=='table' and 't' or e,c) end\n", f"do local ok,e=pcall(function() {loop} end) print(ok,type(e)) end\n"]) + "print(s,cnt)\n"
        return s


def main():
    sprint, first, count = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    luajit = sys.argv[4] if len(sys.argv) > 4 else "luajit"
    bad = err = 0
    for seed in range(first, first + count):
        src = Gen(seed).program()
        path = os.path.join(tempfile.gettempdir(), f"luaretfuzz_{seed}.lua")
        with open(path, "w") as f:
            f.write(src)
        try:
            want = subprocess.run([luajit, "-joff", path], capture_output=True, timeout=20)
        except subprocess.TimeoutExpired:
            os.unlink(path)
            continue
        err += want.returncode != 0
        ok = True
        for m in MODES:
            try:
                got = subprocess.run([sprint, "lua", path], capture_output=True, timeout=60, env={**os.environ, **m})
            except subprocess.TimeoutExpired:
                got = None
            if got is None or got.stdout != want.stdout or (got.returncode != 0) != (want.returncode != 0):
                print("differs:", path, m, "timeout" if got is None else got.returncode, flush=True)
                ok = False
                break
        bad += not ok
        if ok:
            os.unlink(path)
    print(f"luaretfuzz: {count} programs, {bad} differ, {err} end in an error")
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
