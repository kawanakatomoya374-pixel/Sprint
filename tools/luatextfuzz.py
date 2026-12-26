#!/usr/bin/env python3
"""Random hot loops over Lua's string functions: Sprint against its interpreter and, when there is one, LuaJIT without its JIT.
usage: luatextfuzz.py SPRINT [FIRSTSEED [COUNT]]      (SPRINT_* settings are passed on)"""
import os, random, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

WORDS = ["hello world", "a,b,,c", "x", "", "Key=Value; other = 12", "aaaabbbccd", "The Quick Brown Fox 1234", "3.50", "-7", "tab\\tnew\\nline"]
PATS = ["o", ",", "l+", "%a+", "%d+", "^%s*", "%s+", "(%a)(%d?)", "[^,]*", "=", "%w+$", "", "zz", "%.", "(a+)b", "(%w+)=(%w+)", "()%a", "(%d+)%.?(%d*)", "(%a+)[^%a]+(%a+)", "."]
NUMS = ["12", "-4", "0.5", "3.0", "0x1F", " 8 ", "1e2", "z", "", "123456789012", "9007199254740993", "-0", ".5", "5.", "1.7976931348623157"]
FMTS = [("%d", "i"), ("%s", "a"), ("%5d|", "i"), ("%.2f", "n"), ("%x", "p"), ("%%", ""), ("[%s]", "s"), ("%5s", "s"), ("%-4s.", "a"), ("%g", "n")]


class Gen:
    def __init__(self, seed):
        self.r = random.Random(seed)

    def pick(self, *a): return self.r.choice(a)

    def int(self, d=2):
        r = self.r
        if d == 0 or r.random() < 0.3: return self.pick("i", "n", str(r.randint(-3, 9)), "i%%%d" % r.randint(2, 17), "#s", "#t[i%#t+1]")
        return self.pick("(%s+%s)", "(%s-%s)", "(%s*%s)%%1009") % (self.int(d - 1), self.int(d - 1))

    def num(self): return self.pick(self.int(1), "(%s)*0.25" % self.int(1), "(%s)*1000000007" % self.int(0))

    def str(self, d=2):
        r = self.r
        if d == 0 or r.random() < 0.2: return self.pick("s", "u", "t[i%#t+1]", "t[(%s)%%#t+1]" % self.int(0), '"%s"' % r.choice(WORDS))
        k, a = r.randrange(12), self.str(d - 1)
        if k < 3: return "(" + "..".join(self.pick(lambda: self.str(d - 1), lambda: "(%s)" % self.num())() for _ in range(r.randint(2, 4))) + ' .."")'
        if k == 3: return "(%s):sub(%s,%s)" % (a, self.int(1), self.int(1))
        if k == 4: return "(%s):sub(%s)" % (a, self.int(1))
        if k == 5: j = self.int(1); return "(%s):sub(%s,%s)" % (a, j, j)
        if k == 6: return "(%s):%s()" % (a, self.pick("upper", "lower", "reverse"))
        if k == 7: return "tostring(%s)" % self.pick(self.num(), a)
        if k == 8: return "string.char((%s)%%26+97%s)" % (self.int(1), self.pick("", ",(%s)%%10+48" % self.int(0)))
        if k == 9: return "(%s):rep((%s)%%4)" % (a, self.int(1))
        f, args = "", []
        for _ in range(r.randint(1, 3)):
            x, w = r.choice(FMTS)
            f += x + self.pick("", "-", " ")
            if w: args.append(self.int(1) if w == "i" else "math.abs(%s)" % self.int(1) if w == "p" else self.num() if w == "n" else self.str(d - 1) if w == "s" else self.pick(self.num(), self.str(0)))
        return "string.format(%s)" % ",".join(['"%s"' % f] + args)

    def cond(self):
        return self.pick("%s==%s" % (self.str(1), self.str(0)), "#(%s)>%s" % (self.str(1), self.int(0)), "(%s)%%%d==0" % (self.int(1), self.r.randint(2, 9)), "%s<%s" % (self.str(0), self.str(1)))

    def stmt(self, d=2):
        r, k = self.r, self.r.randrange(16)
        if k == 0: return "s=%s if #s>40 then s=s:sub(1,%d) end" % (self.str(), r.randint(0, 20))
        if k == 1: return "u=%s if #u>30 then u='' end" % self.str(1)
        if k == 2: return "t[(%s)%%#t+1]=(%s):sub(1,24)" % (self.int(1), self.str())
        if k == 3: return "local v=%s h=mix(h,v)" % self.str()
        if k in (4, 5):
            p, plain = r.choice(PATS), r.random() < 0.4
            c = "(%s):find(\"%s\"%s)" % (self.str(1), p, ",%s%s" % (self.int(1), ",true" if plain else "") if plain or r.random() < 0.6 else "")
            return "local a,b,c=%s if a then n=(n+a*7+b)%%100003 if c then h=mix(h,c) end else %s end" % (c, self.stmt(0) if d else "n=n+1")
        if k == 6 and d: return "if %s then %s else %s end" % (self.cond(), self.stmt(d - 1), self.stmt(d - 1))
        if k == 7 and d: return "for j=1,%s do %s end" % (self.pick("3", "i%4", "#s%5"), self.stmt(d - 1))
        if k == 8 and d: return "local p,g=1,0 while g<20 do local a,b=s:find(\"%s\",p%s) if not a then break end n=(n+a)%%100003 p=b+%d g=g+1 end" % (r.choice(PATS), self.pick("", ",true"), r.randint(1, 2))
        if k == 9: return "k[%s]=(k[%s] or 0)+1" % ((("\"k\"..(%s)%%37" % self.int(1)),) * 2)
        if k in (11, 12):
            p, at = r.choice(PATS), self.pick("", "," + self.int(1))
            return "local a,b=(%s):match(\"%s\"%s) if a then h=mix(h,tostring(a)..tostring(b)) else %s end" % (self.str(1), p, at, self.stmt(0) if d else "n=n+1")
        if k == 13: return "local a=0 for x,y in (%s):gmatch(\"%s\") do a=a+1 if a>%d then break end h=mix(h,tostring(x)..a..tostring(y)) end" % (self.str(1), r.choice(PATS), r.randint(3, 30))
        if k == 14:
            what = self.pick("m[(%s)%%#m+1]" % self.int(1), "tostring(%s)" % self.num(), self.str(1), 'string.format("%%02x",(%s)%%256),16' % self.int(1), "(%s):match(\"%%d+\") or \"1\"" % self.str(1))
            return "local v=tonumber(%s) if v then if v==v and v<1e9 and v>-1e9 then f=f*0.5+v n=(n+math.floor(v))%%100003 end else n=n+1 end" % what
        if k == 15: return "local v,q=(%s):gsub(\"%s\",%s) n=(n+q)%%100003 h=mix(h,v)" % (self.str(1), r.choice(PATS), self.pick('""', '"<%0>"', '"x"', 'string.upper', '{a="b",l="",["1"]="one"}', 'function(c) return "<"..c..">" end', 'function(c,d) if #c>1 then return nil end return #c+n%7 end', 'function(c) n=(n+(c:byte() or 0))%99991 return c:rep(2) end', 'function(c) return (c:gsub("%w",function(x) return x:upper().."." end)) end', 'function(c) return c~="a" and c:sub(-1) end'))
        return "n=(n+#(%s))%%100003" % self.str(1)

    def text(self):
        r = self.r
        body = "\n    ".join("do %s end" % self.stmt() for _ in range(r.randint(1, 4)))
        words = ",".join('"%s"' % w for w in r.sample(WORDS, r.randint(2, len(WORDS))))
        return """local function mix(h,v) for q=1,#v do h=(h*31+v:byte(q))%%1000000007 end return h end
local function run(cnt,s,u)
  local t,k,h,n,f={%s},{},7,0,0
  local m={%s}
  for i=1,cnt do
    %s
  end
  local c=0 for key,v in pairs(k) do c=c+v*#key end
  return h,n,f,c,s,u,table.concat(t,"/")
end
for _,c in ipairs{3,%d,%d} do print(pcall(run,c,"%s","%s")) end
""" % (words, ",".join('"%s"' % w for w in r.sample(NUMS, r.randint(1, len(NUMS)))), body, r.randint(70, 200), r.randint(300, 900), r.choice(WORDS), r.choice(WORDS))


def run(cmd, env=None):
    try: p = subprocess.run(cmd, capture_output=True, timeout=60, env=dict(os.environ, **(env or {})))
    except subprocess.TimeoutExpired: return b"timeout"
    return b"crash %d" % p.returncode if p.returncode < 0 else p.stdout


def one(a):
    sprint, seed, d, lj = a
    f = os.path.join(d, "luatextfuzz_%d.lua" % seed)
    with open(f, "w") as o: o.write(Gen(seed).text())
    got = run([sprint, "lua", f])
    if got != run([sprint, "lua", f], {"SPRINT_JIT": "0"}): return seed, "jit", f
    if lj and b"false\t" not in got and got != run([lj, "-joff", f]): return seed, "luajit", f
    os.unlink(f)
    return None


def main():
    sprint, first, count = os.path.abspath(sys.argv[1]), int((sys.argv + ["1"])[2]) if len(sys.argv) > 2 else 1, int(sys.argv[3]) if len(sys.argv) > 3 else 300
    d = tempfile.mkdtemp(prefix="luatextfuzz_")
    with ThreadPoolExecutor(os.cpu_count()) as p: bad = [x for x in p.map(one, ((sprint, s, d, shutil.which("luajit")) for s in range(first, first + count))) if x]
    for b in bad: print("DIFFERS seed %d (%s): %s" % b)
    print("%d programs, %d differ" % (count, len(bad)))
    if not bad: os.rmdir(d)
    return 1 if bad else 0


if __name__ == "__main__": sys.exit(main())
