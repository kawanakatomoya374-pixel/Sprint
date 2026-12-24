#!/usr/bin/env python3
"""Differential fuzzer for the state a trace restores when the check of an array write fails at the end of an iteration: accumulators (few, or
more than there are registers) next to writes into arrays whose layout, element type or length changes part way.
usage: jitfuzz_stores.py FROM TO SPRINT [SPRINT...]   (the seeds FROM .. TO - 1; failing programs are kept in a new temporary directory)"""
import os, random, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
D = tempfile.mkdtemp(prefix='jitfuzz_stores')
bins=sys.argv[3:]
def prog(t):
    r=random.Random(t); na=r.randint(1,9); acc=['s%d'%k for k in range(na)]; fl=[r.random()<.3 for _ in acc]
    stm=[]
    for a,f in zip(acc,fl): stm.append('%s %s %s'%(a,r.choice(['+=','-=','+=']),r.choice(['0.5','x','1.25'] if f else ['2','i','b','s%d'%r.randrange(na) if not any(fl) else 'i'])))
    st=[r.choice(['a[i]','a[b]','M[b][1]','M[b][i % 3]','q[b]','a[i // 2]'])+' = '+r.choice(['i','i % 7','b','x' if r.random()<.3 else 'i']) for _ in range(r.randint(1,3))]
    body=stm+st; 
    if r.random()<.6: r.shuffle(body)
    else: body=st+stm
    flip=r.choice(['M[b][2] = 0.5','a[1] = 2.5','q[0] = "s"','M[b] = [1, 2]','a.pop()','M[b] = [1.5, 2.5, 3.5]'])
    P='func run(n, b, a, x):\n    let M = [[1, 2, 3], [2, 3, 4], [3, 4, 5]]\n    let q = [1, 2, 3]\n    let res = []\n'
    P+=''.join('    let %s = %s\n'%(a,'0.0' if f else '0') for a,f in zip(acc,fl))
    P+='    try:\n        for i in range(n):\n            if i == %d:\n                %s\n'%(r.choice([70,150,999]),flip)
    P+=''.join('            %s\n'%x for x in body)
    P+='    catch e:\n        res.append(e.kind)\n    return [res, %s, M, q, len(a), a[0], a[60]]\n'%', '.join(acc)
    P+='let a = [k for k in range(%d)]\nfor z in range(3):\n    print(run(300, 2, a, 0.5))\n'%r.choice([300,300,200,151])
    return P
def one(t):
    f='%s/g%d.sp'%(D,t); open(f,'w').write(prog(t)); out=[]
    ref=subprocess.run([bins[0],'run','--no-jit',f],capture_output=True,text=True).stdout
    if 'run' in ref or not ref: return t,None
    for b in bins: out.append(subprocess.run([b,'run',f],capture_output=True,text=True).stdout==ref)
    if all(out): os.remove(f)
    return t,out
bad=[0]*len(bins); ex=[None]*len(bins); none=0; N=0
with ThreadPoolExecutor(4) as p:
    for t,o in p.map(one,range(int(sys.argv[1]),int(sys.argv[2]))):
        N+=1
        if o is None: none+=1; continue
        for k,x in enumerate(o):
            if not x: bad[k]+=1; ex[k]=ex[k] or t
print('programs',N,'unusable',none,[(os.path.basename(b),n,e) for b,n,e in zip(bins,bad,ex)])
