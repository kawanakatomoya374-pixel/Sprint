#!/usr/bin/env python3
"""Lua tables that are a list and an object at once (t[1 .. n] next to t.n, t.name ...), in random loops: Sprint against LuaJIT.

usage: luamixfuzz.py SPRINT FIRST_SEED COUNT [LUAJIT]
Every program runs in several modes (compiled, traces from the first iterations on, interpreter only, a small nursery with checks).
Only what both define is compared: `#t` where the list has no holes, sums over pairs() instead of its order."""
import os, random, subprocess, sys, tempfile

MODES = ({}, {"SPRINT_TRACE_MIN_ITERS": "1"}, {"SPRINT_JIT_THRESHOLD": "3"}, {"SPRINT_TRACE_JIT": "0"}, {"SPRINT_JIT": "0"},
         {"SPRINT_GC_VERIFY": "1", "SPRINT_GC_NURSERY_KB": "32"})
NAMES = ["n", "x", "y", "tag", "hp", "w", "left", "sum", "k1", "k2"]


class Gen:
    def __init__(self, seed):
        self.r = random.Random(seed)
        self.depth = 0
        self.holes = set()     # tables that may have holes: no # of them

    def num(self):
        return self.r.choice(["i", "j", "s%7", "1", "2", "3.5", "i*2", "i%5+1"])

    def tab(self):
        return self.r.choice(["a", "b", "c", "o"])

    def op(self):
        r, t = self.r, self.tab()
        nm = r.choice(NAMES[1:])
        dense = t not in self.holes
        ops = [
            lambda: f"{t}.n={t}.n+1 {t}[{t}.n]={self.num()}",
            lambda: f"{t}.n={t}.n+1 {t}[{t}.n]={self.num()}",
            lambda: f"if {t}.n>0 then s=(s+({t}[{t}.n] or 0))%1000003 {t}[{t}.n]=nil {t}.n={t}.n-1 end",
            lambda: f"s=(s+({t}[i%({t}.n+1)] or 1))%1000003",
            lambda: f"if {t}[i%({t}.n+1)] then {t}[i%({t}.n+1)]={self.num()} end",
            lambda: f"{t}.{nm}=({t}.{nm} or 0)+{self.num()}",
            lambda: f"{t}.{nm}=nil",
            lambda: f"s=(s+({t}.{nm} or 2))%1000003",
            lambda: f"for k,v in pairs({t}) do if type(k)=='number' then s=(s+k*v)%1000003 else s=(s+v)%1000003 end end",
            lambda: f"for k in pairs({t}) do s=s+1 end",
            lambda: f"for q,v in ipairs({t}) do s=(s+q*v)%1000003 if q>20 then break end end",
            lambda: f"{t}['z'..i%{r.randint(2, 14)}]={self.num()}",
            lambda: f"s=(s+({t}['z'..i%5] or 0))%1000003",
            lambda: f"for q=1,{t}.n do s=(s+({t}[q] or 0))%1000003 end",
            lambda: f"s=s+(rawget({t},{r.randint(0, 9)}) or 1)%97",
            lambda: f"local k,v=next({t}) if k then s=s+(type(v)=='number' and 1 or 2) end",
            lambda: f"s=s+({t}[{r.randint(1, 6)}.0] or 0)%97",
            lambda: f"{t}.n={t}.n+1 {t}[{t}.n+0.0]={self.num()}",
        ]
        if dense:
            ops += [
                lambda: f"table.insert({t},{self.num()}) {t}.n={t}.n+1",
                lambda: f"if {t}.n>0 then s=(s+table.remove({t}))%1000003 {t}.n={t}.n-1 end",
                lambda: f"if {t}.n>2 then s=(s+table.remove({t},{r.randint(1, 2)}))%1000003 {t}.n={t}.n-1 end",
                lambda: f"if {t}.n>2 then table.insert({t},{r.randint(1, 3)},{self.num()}) {t}.n={t}.n+1 end",
                lambda: f"s=s+#{t}",
                lambda: f"s=s+#{t}",
                lambda: f"{t}[#{t}+1]={self.num()} {t}.n={t}.n+1",
                lambda: f"if {t}.n>1 and {t}.n<200 then local p,q=unpack({t}) s=(s+p+q)%1000003 end",
                lambda: f"if {t}.n<60 then table.sort({t}) end",
            ]
        if t == "o":
            ops += [lambda: f"o:push({self.num()})", lambda: "s=(s+(o:pop() or 0))%1000003", lambda: "s=s+o:size()", lambda: f"s=(s+(o:get(i%{r.randint(3, 30)}) or 0))%1000003"]
        if r.random() < 0.04 and t != "o":
            self.holes.add(t)
            return f"{t}[{r.choice(['i*3', '-i', '1000+i', 'i%9'])}]={r.choice(['nil', '1', 'i'])}"
        if r.random() < 0.05:
            self.holes.discard(t)
            e = "setmetatable({n=0},O)" if t == "o" else r.choice(["{n=0}", "{n=0,x=1,y=2,w=3,tag=4,hp=5,left=6,sum=7,k1=8}", "{1,2,3,n=3}", "{n=2,5,6}"])
            return f"if i%{r.randint(5, 40)}==0 then {t}={e} end"
        return r.choice(ops)()

    def block(self, n):
        out = []
        for _ in range(n):
            x = self.r.random()
            if x < 0.12 and self.depth < 2:
                self.depth += 1
                out.append(f"for j=1,{self.r.randint(2, 12)} do {self.block(self.r.randint(1, 3))} end")
                self.depth -= 1
            elif x < 0.24:
                out.append(f"if i%{self.r.randint(2, 6)}==0 then {self.op()} else {self.op()} end")
            else:
                out.append(f"do {self.op()} end")
        return " ".join(out)

    def program(self):
        r = self.r
        head = ("local O={} O.__index=O function O:push(v) self.n=self.n+1 self[self.n]=v end function O:pop() local v=self[self.n] if v then self[self.n]=nil self.n=self.n-1 end return v end\n"
                "function O:size() return self.n end function O:get(i) return self[i] end\n"
                "local a,b,c,o={n=0},{n=3,4,5,6},{n=0,x=1,y=2},setmetatable({n=0},O) local s=0 local j=1\n")
        # which tables have holes is known only from the program's order: the loops are generated first, holes hold for the whole program
        loops = []
        for _ in range(r.randint(1, 4)):
            loops.append((r.choice([30, 80, 150, 400]), r.randint(1, 5)))
        state = r.getstate()
        for _ in range(3):   # until no more tables turn out to have holes
            before = set(self.holes)
            r.setstate(state)
            body = "".join(f"for i=1,{n} do {self.block(k)} end\nprint(s)\n" for n, k in loops)
            if self.holes == before:
                break
        tail = ("for _,t in ipairs({a,b,c,o}) do local q,e=0,0 for k,v in pairs(t) do e=e+1 q=(q+(type(k)=='number' and k*v or #k*v))%1000003 end print(t.n,q,e,t[1],t[2],t[t.n],t.x,t.z1) end\n")
        return head + body + tail


def main():
    sprint, first, count = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    luajit = sys.argv[4] if len(sys.argv) > 4 else "luajit"
    bad = err = 0
    for seed in range(first, first + count):
        src = Gen(seed).program()
        path = os.path.join(tempfile.gettempdir(), f"luamixfuzz_{seed}.lua")
        with open(path, "w") as f:
            f.write(src)
        try:
            want = subprocess.run([luajit, path], capture_output=True, timeout=20)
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
    print(f"luamixfuzz: {count} programs, {bad} differ, {err} end in an error")
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
