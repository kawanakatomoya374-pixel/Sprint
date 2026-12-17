import re
import json,sys
from compact_eval import *
m=json.load(open("conv.json"))
ASK_A="Summarize our conversation so far in at most 120 words. Keep names, facts, numbers, decisions and open questions. Reply with the summary only."
ASK_B="Write a compact memory note of our conversation so far for your own later use. Sections: USER FACTS, DECISIONS, NAMES/NUMBERS/DATES (copy every identifier, number, date and name exactly), PREFERENCES, OPEN TASKS. Skip small talk and general knowledge you explained. Use terse lines. Maximum 180 words."
def summ(msgs,ask,model,prev=None):
    pre=[]
    if prev: pre=[{"role":"user","content":"[Earlier memory note] "+prev},{"role":"assistant","content":"Understood."}]
    return chat(pre+msgs+[{"role":"user","content":ask}],model=model,mt=900)
def shrink(msgs):
    return [{"role":x["role"],"content":(x["content"][:90]+" ..." if x["role"]=="assistant" and len(x["content"])>140 else x["content"])} for x in msgs]
def strat(name,model):
    old=m[:-3]; tail=m[-3:]
    if name=="A": return summ(old,ASK_A,model)
    if name=="B": return summ(old,ASK_B,model)
    if name=="C":
        h=len(old)//2//2*2
        s1=summ(old[:h],ASK_B,model); return summ(old[h:],ASK_B,model,prev=s1)
    if name=="D": return summ(shrink(old),ASK_B,model)
def score(s):
    tail=m[-3:]; ok=0; miss=[]
    for f in FACTS:
        a=chat([{"role":"system","content":"Answer briefly."},{"role":"user","content":"[Summary of the earlier conversation] "+s},{"role":"assistant","content":"Understood."}]+tail+[{"role":"user","content":f[1]}],mt=200)
        if f[2].lower() in a.lower(): ok+=1
        else: miss.append(f[2])
    return ok,miss

KEYS=["Mizuno","Sendai","Kinako","BLUEHERON","48,500",r"March 14|14(th)? March|2027-03-14","shellfish","8443","bullet","Daichi","PostgreSQL",r"rel.4\.2"]
ASK_M="Merge the new messages into the earlier memory note. Keep EVERY entry of the earlier note unless it is contradicted; add new user facts, decisions, names, numbers, dates, preferences exactly. Same sections, terse lines, maximum 220 words, output only the note."
def retention(s):
    miss=[k for k in KEYS if not re.search(k,s,re.I)]
    return len(KEYS)-len(miss),miss
def strat2(name,model):
    old=m[:-3]
    if name=="A": return summ(old,ASK_A,model)
    if name=="B": return summ(old,ASK_B,model)
    if name=="D": return summ(shrink(old),ASK_B,model)
    if name in("C","E"):
        ask2=ASK_B if name=="C" else ASK_M
        out=None
        for i in range(0,len(old),24):
            part=old[i:i+24]
            out=summ(part,ASK_B if out is None else ask2,model,prev=out)
        return out
model=sys.argv[1]
for n in sys.argv[2:]:
    s=strat2(n,model); ok,miss=retention(s); print(model,n,"len",len(s),"retained %d/12"%ok,"missed",miss,flush=True)
    open("sum2_%s_%s.txt"%(model.replace('/','_'),n),"w").write(s)
