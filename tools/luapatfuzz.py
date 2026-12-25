#!/usr/bin/env python3
"""Random patterns for Lua's string.find / match / gmatch / gsub: the results and the error texts of `sprint lua` and LuaJIT are compared.
usage: luapatfuzz.py SPRINT LUAJIT SEED [PATTERNS] [-o FILE.lua: only write the program]"""
import os, random, subprocess, sys, tempfile
sprint, luajit, seed = sys.argv[1:4]
random.seed(int(seed))
count = int(sys.argv[4]) if len(sys.argv) > 4 else 400
def item():
    r=random.random()
    if r<.35: c=random.choice('abcx -_1')
    elif r<.55: c='%'+random.choice('adlswupxcgAWDSz.%-+[')
    elif r<.75: c='['+random.choice(['','^'])+''.join(random.choice(['a','b','x','1','a-c','0-5','%w','%s','-','.','%]',']x']) for _ in range(random.randint(1,3)))+']'
    elif r<.83: c='.'
    elif r<.87: return '%b'+random.choice(['()','ab','xx'])
    elif r<.90: return '%f['+random.choice(['%w','^a','ab','%s'])+']'
    elif r<.93: return '%'+random.choice('1123')
    elif r<.95: return random.choice(['(',')','[','%','[a','$','^','%f','%b','%bx'])
    else: return '()'
    return c+random.choice(['','','','*','+','-','?'])
def pat():
    p=''; o=0
    for _ in range(random.randint(1,6)):
        if random.random()<.2: p+='('; o+=1
        p+=item()
        if o and random.random()<.4: p+=')'; o-=1
    if random.random()<.95: p+=')'*o
    if random.random()<.15: p='^'+p
    if random.random()<.12: p+='$'
    return p
def text(): return ''.join(random.choice('aabbccx1 (-)_.\n]') for _ in range(random.randint(0,14)))
def q(s): return '"'+''.join('\\%03d'%ord(c) for c in s)+'"'
out=['local function sh(...) local t={...} for i=1,select("#",...) do t[i]=tostring(t[i]) end return table.concat(t,"|") end local h=0 local function e(...) local r=sh(pcall(...)) print(r) end']
for _ in range(count):
    p=q(pat()); 
    for k in range(6):
        t=q(text()); init=random.choice(['nil','nil','1','3','-2','20'])
        out.append(f'e(string.find,{t},{p},{init}) e(string.match,{t},{p},{init}) e(string.gsub,{t},{p},{q(random.choice(["<%0>","z","%1","","%%"]))},{random.choice(["nil","nil","2","0"])})')
        out.append(f'e(string.gsub,{t},{p},function(...) return select("#",...)..(...) end) e(function() local r={{}} for a,b,c in string.gmatch({t},{p}) do r[#r+1]=sh(a,b,c) if #r>30 then break end end return sh(unpack(r)) end)')
src='\n'.join('do '+l+' end' if i else l for i,l in enumerate(out))
# split in functions: many constants
f = sys.argv[6] if len(sys.argv) > 6 else os.path.join(tempfile.mkdtemp(), 'p.lua')
L=src.split('\n'); body=L[0].replace('local function sh','function sh').replace('local h=0 local function e','function e')+'\n'+'\n'.join('do local function _() '+' '.join(L[1+i:7+i])+' end _() end' for i in range(0,len(L)-1,6))
open(f, 'w').write(body + '\n')
if len(sys.argv) > 6: sys.exit(0)
a=subprocess.run([luajit, f],capture_output=True); b=subprocess.run([sprint, 'lua', f],capture_output=True)
x=a.stdout.split(b'\n'); y=b.stdout.split(b'\n')
d=[i for i in range(min(len(x),len(y))) if x[i]!=y[i]]
print('seed', seed, len(x),len(y),'diff',len(d),a.stderr[:200],b.stderr[:200])
for i in d[:4]: print(' LJ',x[i][:150],'\n SP',y[i][:150])
sys.exit(1 if d or len(x) != len(y) else 0)
