#!/usr/bin/env python3
"""Random Lua programs over linked objects (references stored into fields, lists and maps, objects made and dropped, methods, many live
values at once), run by Sprint and by LuaJIT: the output must be the same.
usage: lualinkfuzz.py SPRINT LUAJIT COUNT [SEED]"""
import os, random, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

REFS = ["next", "prev", "alt"]
NUMS = ["v", "k", "w"]


class Gen:
    def __init__(self, r):
        self.r = r

    def node(self, names):
        """an expression that is always a node"""
        r = self.r
        e = r.choice(names)
        if r.random() < .5:
            e += "." + r.choice(REFS)
            if r.random() < .3:
                e += "." + r.choice(REFS)
        elif r.random() < .2:
            e = "pool[%s%%%d+1]" % (r.choice(["i", "x"]), self.n)
        return e

    def num(self, names):
        r = self.r
        k = r.random()
        if k < .45:
            return self.node(names) + "." + r.choice(NUMS)
        if k < .6:
            return r.choice(["i", "x", "s", "y"])
        if k < .7:
            return str(r.randint(-3, 9))
        return "(%s%s%s)%%%d" % (self.num(names), r.choice(["+", "-", "+", "*"]), self.num(names), r.choice([7, 64, 1000, 4097]))

    def cond(self, names):
        r = self.r
        k = r.random()
        if k < .35:
            return "%s %s %s" % (self.num(names), r.choice(["<", ">", "<=", ">=", "==", "~="]), self.num(names))
        if k < .6:
            return "%s %s %s" % (self.node(names), r.choice(["==", "~="]), self.node(names))
        if k < .8:
            return "i%%%d==%d" % (r.choice([2, 3, 5, 17, 40]), r.randint(0, 1))
        return "%smap[%s%%%d]" % (r.choice(["", "not "]), r.choice(["i", "x", "s"]), r.choice([7, 30, 200]))

    def block(self, names, depth, ind):
        r = self.r
        out = []
        names = list(names)
        for _ in range(r.randint(1, 6 if depth == 0 else 3)):
            k = r.random()
            if k < .22:
                nm = "n%d" % self.c
                self.c += 1
                out.append("local %s=%s" % (nm, self.node(names)))
                names.append(nm)
            elif k < .45:
                out.append("%s.%s=%s" % (self.node(names), r.choice(REFS), self.node(names)))
            elif k < .6:
                out.append("%s.%s=%s" % (self.node(names), r.choice(NUMS), self.num(names)))
            elif k < .68:
                nm = "n%d" % self.c
                self.c += 1
                out.append("local %s={next=%s,prev=%s,alt=%s,v=%s,k=%s,w=%d}" % (nm, self.node(names), self.node(names), self.node(names), self.num(names), self.num(names), r.randint(0, 9)))
                names.append(nm)
            elif k < .73:
                out.append("pool[%s%%%d+1]=%s" % (r.choice(["i", "x"]), self.n, self.node(names)))
            elif k < .78:
                out.append("map[%s%%%d]=%s" % (r.choice(["i", "x", "s"]), r.choice([7, 30, 200]), r.choice(["nil", self.node(names)])))
            elif k < .81:
                out.append("%s:%s(%s)" % (self.node(names) if r.random() < .3 else "o", r.choice(["link", "drop", "bump"]), self.node(names)))
            elif k < .87:
                p = r.choice(self.pts)
                nm = "p%d" % self.c
                self.c += 1
                o2 = [self.num(names) for _ in range(r.randint(1, 4))]
                out.append(r.choice([
                    "local %s={%s} s=(s+%s[1]*3+#%s)%%100003" % (nm, ",".join(o2), nm, nm),
                    "%s={%s}" % (p, ",".join(["i", "x"] + o2[:2])),
                    "q[#q+1]={%s}" % ",".join(["s"] + o2),
                    "q[#q+1]=%s q[#q+1]={%s,2}" % (p, o2[0]),
                    "%s[%d]=%s" % (p, r.randint(1, 2), o2[0]),
                    "local %s=q[i%%#q+1] s=(s+%s[1]+#%s)%%100003" % (nm, nm, nm),
                    "local %s={%s,{%s,i}} %s[1]=%s[2][1] s=(s+%s[1])%%100003 q[#q+1]=%s[2]" % (nm, o2[0], o2[-1], nm, nm, nm, nm),
                    "local %s=#q lst[i%%3+1]=i s=(s+#q-%s+#lst)%%100003 lst[#lst+1]=i" % (nm, nm),
                    "local %s={%s} if %s then %s=%s end %s[1]=i s=(s+%s[1])%%100003" % (nm, ",".join(o2), self.cond(names), p, nm, nm, p),
                    "if #q>40 then q[#q]=nil q[#q]=nil end"]))
            elif k < .885 or (self.names and r.random() < .35):
                out.append(self.extra(names))
            elif k < .92 and depth < 2:
                out.append("if %s then" % self.cond(names))
                out += self.block(names, depth + 1, ind + 1)
                if r.random() < .5:
                    out.append("else")
                    out += self.block(names, depth + 1, ind + 1)
                out.append("end")
            elif k < .95:
                out.append("s=(s+%s)%%100003" % self.num(names))
            else:
                out.append("%s=(%s*31+%s)%%65521" % (r.choice(["x", "y"]), r.choice(["x", "y"]), self.num(names)))
        return out

    def extra(self, names):
        """names only known at run time, operators and calls of tables, coroutines, table functions, lists of values"""
        r = self.r
        nm = "e%d" % self.c
        self.c += 1
        c, d = r.choice(["ca", "cb", "cc"]), r.choice(["ca", "cb", "cc"])
        key = lambda: r.choice(["ks[i%%%d+1]" % r.randint(1, 5), "ks[x%%%d+1]" % r.randint(1, 5), "kk", "'b'", "ks[%d]" % r.randint(1, 5)])
        k1, k2, n1, n2 = key(), key(), self.num(names), self.num(names)
        va, vb = r.choice(["va", "vb"]), r.choice(["va", "vb", "vc"])
        return r.choice([
            "%s[%s]=(%s[%s] or 0)+1" % (c, k1, c, k1),
            "local %s=%s %s[%s]=((%s[%s] or 0)+%s)%%10007" % (nm, k1, c, nm, c, nm, n1),
            "local %s=%s %s[%s]=(%s[%s] or 1)+2 s=(s+(%s[%s] or 3))%%100003" % (nm, k1, c, nm, c, nm, d, k2),
            "%s.a=%s s=(s+(%s[%s] or 5))%%100003" % (c, n1, d, k1),
            "local %s=%s %s[%s]=(%s[%s] or 0)+1 s=(s+%s.a)%%100003 %s.a=i" % (nm, k1, c, nm, c, nm, d, c),
            "%s[%s]=%s" % (c, k1, r.choice(["nil", n1, "i"])) if k1 != "kk" else "kk=%s" % k2,
            "kk=%s" % k1,
            "%s=%s+%s if %s.p>9999 then %s=V(1,2) end" % (va, va, vb, va, va),
            "%s=-%s s=(s+%s.p)%%100003" % (va, vb, va),
            "s=(s+%s(%s)+%s.q)%%100003" % (vb, n1, va),
            "%s=V(%s,%s)" % (va, n1, n2),
            "if %s%s%s then s=(s+1)%%100003 end" % (va, r.choice(["==", "~="]), vb),
            "table.insert(lst,%s) if #lst>50 then lst={1} end" % n1,
            "if type(%s)=='%s' then s=(s+7)%%100003 end" % (r.choice([n1, c + "[" + k1 + "]", "s", "map[i%30]", "kk"]), r.choice(["number", "nil", "table", "string"])),
            "s=(s+gen())%100003",
            "s=(s+many(%s,%s))%%100003" % (n1, r.choice(["give(i)", "give(%s)" % n2, n2, "i,x,s"])),
            "local %s={give(%s)} s=(s+#%s)%%100003" % (nm, n1, nm),
            "local %s,%sb,%sc=pk(%s) s=(s+%s+%sb*3+(%sc or 5))%%100003" % (nm, nm, nm, r.choice(["i", "x"]), nm, nm, nm),
            "for %s,v in pairs(%s) do s=(s+v*#%s)%%100003 end" % (nm, c, nm),
            "for %s,v in pairs(%s) do %s[%s]=v+1 s=(s+v)%%100003 end" % (nm, c, c, nm),
            "local %s,%sv=next(%s) while %s do s=(s+%sv)%%100003 %s,%sv=next(%s,%s) end" % (nm, nm, c, nm, nm, nm, nm, c, nm),
            "if next(%s)==nil then s=s+1 end" % c,
            "local %s=q2[#q2] q2[#q2]=nil s=(s+(%s or 3)+#q2)%%100003 if #q2<3 then for z=1,9 do q2[#q2+1]=z*i%%50 end end" % (nm, nm),
            "local %s=x%%#q2+1 q2[%s]=q2[#q2] q2[#q2]=nil q2[#q2+1]=%s s=(s+#q2+(q2[%s] or 1))%%100003" % (nm, nm, n1, nm),
            "if fl[i%%16+1] then s=s+1 end if not fl[x%%16+1] then y=(y+3)%%1000 end fl[%s%%16+1]=not fl[%s%%16+1]" % (r.choice(["i", "x"]), r.choice(["i", "x"])),
            "fo.on=not fo.on if fo.on then s=(s+%s)%%100003 end" % n1,
            "local %s=txt:sub(i%%#txt+1,i%%#txt+1) if %s==%s then s=s+1 elseif %s%s'%s' then y=(y+1)%%1000 end" % (nm, nm, r.choice(["'a'", "' '", "'ab'", "txt:sub(1,1)"]), nm, r.choice(["<", ">", "<=", ">="]), r.choice("a1 z")),
            "local %s=pq[i%%8+1] if %s.nx==nil then %s.nx=%s else s=(s+%s.nx)%%100003 end" % (nm, nm, nm, n1, nm),
            "if i%%%d==0 then pq[x%%8+1]={v=i} end local %s=pq[y%%8+1] %s.w=(%s.w or 1)+%s.v" % (r.randrange(2, 9), nm, nm, nm, nm),
            "local %s={v=%s} head.link=%s head=%s if i%%%d==0 then head=pq[1] end" % (nm, n1, nm, nm, r.randrange(3, 40)),
            "local %s=pq[i%%8+1] %s.%s=i s=(s+(pq[x%%8+1].%s or 2))%%100003 if i%%5==0 then pq[y%%8+1]=setmetatable({v=x},PM) end" % (nm, nm, "ab"[r.randrange(2)], "ab"[r.randrange(2)]),
            "local %s={a=i,2,%s} %s=setmetatable(%s,PM) %s.b=x %s=setmetatable(%s,PN) s=(s+%s:g()+%s.b)%%100003" % (nm, n1, nm, nm, nm, nm, nm, nm, nm),
            "local %s={%s} s=(s+%s[%d]+%s[9]*2+#%s)%%100003 mm=%s" % (nm, ",".join(r.choice(["i", "x", "y", "1", "i*2"]) for _ in range(12)), nm, r.randrange(1, 13), nm, nm, nm),
            "s=(s+mm[i%12+1])%100003 mm[i%12+1]=x",
            "zt[x%%%d]=i s=(s+(zt[y%%%d] or 1))%%100003" % (r.randrange(5, 60), r.randrange(5, 60)),
            "if i%%%d==0 then zt={} for z=12,1,-1 do zt[z]=z+x end end" % r.randrange(5, 60),
            "local %s=(function(a) return a>%s end)(i%%7*0.5) if %s then s=s+1 end fl[1]=%s" % (nm, r.choice(["1.5", "x*0.1", "2"]), nm, nm),
            "local %s=i..','..%s..','..(i%%7*0.5)..','..tostring(i%%2==0) s=(s+#%s+%s:byte(#%s-3))%%100003" % (nm, n1, nm, nm, nm),
            "if type(%s)~=type(%s) then s=s+2 end" % (r.choice([c + "[" + k1 + "]", "i", "kk"]), r.choice([d + "[" + k2 + "]", "x", "map[i%7]"]))])

    def program(self):
        r = self.r
        self.names = r.random() < .6
        self.n, self.c = r.choice([3, 5, 20]), 0
        self.pts = ["pa", "pb"]
        o = ["local C={} C.__index=C",
             "function C:link(e) e.next=self.next e.prev=self self.next.prev=e self.next=e self.v=(self.v+1)%1000 end",
             "function C:drop(e) e.prev.next=e.next e.next.prev=e.prev self.w=(self.w+e.k)%1000 end",
             "function C:bump(e) if e.v>self.v then self.alt=e else self.k=(self.k+e.v)%777 end end",
             "local function mk(i) local n=setmetatable({v=i,k=i*7%13,w=1},C) n.next=n n.prev=n n.alt=n return n end",
             "local pool,map={},{}", "for i=1,%d do pool[i]=mk(i) end" % self.n,
             "for i=1,%d do pool[i].next=pool[i%%%d+1] end" % (self.n, self.n), "local o=mk(100)", "local s,x,y=0,1,2", "local pa,pb,q,lst={1,2},{3,4},{{5,6}},{1,2,3}"]
        o += ["local V={} V.__index=V setmetatable(V,{__call=function(_,p,q) return setmetatable({p=p,q=q},V) end})",
              "V.__add=function(a,b) return V(a.p+b.p,(a.q+b.q)%97) end V.__unm=function(a) return V(-a.p,a.q) end",
              "V.__call=function(v,n) return (v.p+n)%1009 end V.__eq=function(a,b) return a.p==b.p end",
              "local va,vb,vc=V(1,2),V(3,4),V(1,5) local ks,kk={'a','b','c','dd','e'..#pool},'a' local ca,cb={a=1,b=2},{a=3,c=4,dd=5} local cc=%s" % r.choice(["ca", "{a=9}"]),
              "local q2={5,6,7,8} local fl={} for i=1,16 do fl[i]=i%3==0 end local fo={on=false} local pq={} for z=1,8 do pq[z]={v=z} end local head=pq[1] local PM={} PM.__index=PM function PM:g() return self.a end local PN=setmetatable({},{__index=PM}) PN.__index=PN function PN:g() return self.b+(self[2] or 0) end local mm={1,2,3,4,5,6,7,8,9,10,11,12} local zt={} local txt='a1 b{2}zz a'",
              "local gen=coroutine.wrap(function() local n=0 while true do n=(n*5+1)%1013 coroutine.yield(n) end end)",
              "local function give(n) if n%3==0 then return 1 elseif n%3==1 then return n,2 end return 3,n,5 end",
              "local function pk(n) return n%7,give(n) end",
              "local function many(...) local a,b,c=... return select('#',...)+(a or 0)+(b or 1)*2+(c or 7) end"]
        for _ in range(r.randint(1, 2)):
            o.append("for i=1,%d do" % r.choice([60, 200, 1500]))
            body = self.block(["o", "pool[1]"], 0, 1)
            o += body
            o.append("x=(x*1103+s+12345)%65536")
            o.append("end")
            o.append("print(s,x,y,o.v,o.k,o.w)")
        o.append("local h=0 for i=1,%d do local n=pool[i] for _=1,20 do h=(h*31+n.v+n.k*3+n.w*7)%%1000003 n=n.next h=h+n.prev.v+n.alt.k end end print(h)" % self.n)
        o.append("local c=0 for k,v in pairs(map) do c=c+k*3+v.v end print(c)")
        o.append("local z=pa[1]+pa[2]*2+pb[1]*3+pb[2]*5+#pa+#pb+#q for i=1,#q do z=(z*7+q[i][1]+#q[i])%1000003 end for i=1,#lst do z=(z*3+lst[i])%1000003 end print(z)")
        o.append("for i=1,#ks do print(ks[i],ca[ks[i]],cb[ks[i]],cc[ks[i]]) end print(va.p,va.q,vb.p,vb.q,vc.p,kk,gen())")
        return "\n".join(o) + "\n"


def run(cmd, path):
    try:
        p = subprocess.run(cmd + [path], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60)
        return p.returncode, p.stdout
    except subprocess.TimeoutExpired:
        return -99, b"timeout"


def main():
    sp, lj, count = sys.argv[1], sys.argv[2], int(sys.argv[3])
    seed = int(sys.argv[4]) if len(sys.argv) > 4 else 1
    d = tempfile.mkdtemp(prefix="lualinkfuzz_")

    def one(n):
        src = Gen(random.Random("%d_%d" % (seed, n))).program()
        path = os.path.join(d, "%d_%d.lua" % (seed, n))
        with open(path, "w") as f:
            f.write(src)
        b = run([lj], path)
        a = run([sp] if sp.endswith(".sh") else [sp, "lua"], path)
        if a[0] != b[0] or (b[0] == 0 and a[1] != b[1]):
            print("DIFF", path, a[0], b[0])
            return 1
        os.remove(path)
        return 0 if b[0] == 0 else 2

    with ThreadPoolExecutor(3) as ex:
        res = list(ex.map(one, range(count)))
    print("%d programs, %d differ, %d end in an error" % (count, res.count(1), res.count(2)))
    return 1 if 1 in res else 0


sys.exit(main())
