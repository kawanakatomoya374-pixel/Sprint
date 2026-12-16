import json, random, re, sys, time, urllib.request, concurrent.futures as cf
URL="https://api.groq.com/openai/v1/chat/completions"
def api(model, msgs, mt, extra=None):
    body={"model":model,"messages":msgs,"max_tokens":mt,"temperature":0.3}
    body.update(extra or {})
    err=None
    for i in range(8):
        try:
            r=urllib.request.Request(URL,json.dumps(body).encode(),{"Authorization":"Bearer x","Content-Type":"application/json","User-Agent":"sp-eval"})
            return json.load(urllib.request.urlopen(r,timeout=90))["choices"][0]["message"]["content"] or ""
        except Exception as e:
            err=e; time.sleep(6+8*i)
    return "ERR %s"%err
def problems(n=30,seed=7):
    r=random.Random(seed); out=[]
    for i in range(n):
        k=i%5
        if k==0:
            a,b,c,d=r.randint(12,40),r.randint(3,9),r.randint(5,20),r.randint(2,6)
            out.append((f"A shop has {a} boxes with {b} pens each. It sells {c} pens and then gets {d} new boxes of {b} pens. How many pens does it have now?",a*b-c+d*b))
        elif k==1:
            a,b,c=r.randint(30,90),r.randint(3,8),r.randint(2,5)
            out.append((f"A train travels {a} km per hour for {b} hours, then {a+10} km per hour for {c} hours. How many km in total?",a*b+(a+10)*c))
        elif k==2:
            a,b,c=r.randint(5,15),r.randint(3,7),r.randint(20,60)
            out.append((f"Maya is {a} years old. Her brother is {b} years older, and their father is {c} years older than the brother. What is the sum of the three ages?",a+(a+b)+(a+b+c)))
        elif k==3:
            a,b,c=r.randint(4,9),r.randint(11,19),r.randint(3,8)
            out.append((f"I think of a number, multiply it by {a}, add {b}, and get {a*c+b}. If I instead multiply it by {a+1} and subtract {c}, what do I get?",(a+1)*c-c))
        else:
            a,b,c=r.randint(150,400),r.randint(15,35),r.randint(2,4)
            out.append((f"A tank holds {a} liters. {b} percent leaks out; then {c} times 7 liters are poured in. How many liters are in the tank? (give an integer)",None))
            n_=a-a*b//100 if a*b%100==0 else None
            out[-1]=(out[-1][0],None)
    return [(q,v) for q,v in out if v is not None]
OFF="You are a friendly assistant inside SprintOS. Answer briefly and clearly. End your reply with the line: Answer: <number>"
def think_prompt(level):
    how={1:"Think briefly first.",2:"Think step by step first, writing out each calculation.",3:"Think step by step first, writing out each calculation, then check your result once more before answering."}[level]
    return "Before answering, write your reasoning between <think> and </think>. "+how+" After </think> give only the final answer, ending with the line: Answer: <number>"
def last_num(t):
    t=re.sub(r"<think>.*?</think>","",t,flags=re.S)
    m=re.findall(r"Answer:\s*\$?(-?[\d,]+(?:\.\d+)?)",t)
    if not m: m=re.findall(r"-?\d[\d,]*(?:\.\d+)?",t)
    if not m: return None
    try: return float(m[-1].replace(",",""))
    except: return None
def run(model, level, extra=None, n=50):
    P=problems(n); sysm = OFF if level==0 else think_prompt(level); mt = 1500
    def one(p):
        t=api(model,[{"role":"system","content":sysm},{"role":"user","content":p[0]}],mt,extra); v=last_num(t)
        if t.startswith("ERR"): return None, 0
        return v is not None and abs(v-p[1])<1e-6, len(t)
    with cf.ThreadPoolExecutor(2) as ex: res=list(ex.map(one,P))
    good=[r for r in res if r[0] is not None]
    return sum(r[0] for r in good), len(good), sum(r[1] for r in good)//max(1,len(good))
if __name__=="__main__":
    model=sys.argv[1]; extra=json.loads(sys.argv[2]) if len(sys.argv)>2 else None
    for lv in (0,1,2,3):
        ok,n,avg=run(model,lv,extra); print(model,"level",lv,"correct %d/%d"%(ok,n),"avg reply chars",avg,flush=True)
