import json, urllib.request, sys, random, time
URL="https://api.groq.com/openai/v1/chat/completions"
def chat(msgs, model="openai/gpt-oss-20b", mt=700, eff="low"):
    body={"model":model,"messages":msgs,"max_tokens":mt,"reasoning_effort":eff}
    for i in range(5):
        try:
            r=urllib.request.Request(URL,json.dumps(body).encode(),{"Authorization":"Bearer x","Content-Type":"application/json","User-Agent":"sp-eval"})
            return json.load(urllib.request.urlopen(r,timeout=60))["choices"][0]["message"]["content"] or ""
        except Exception as e:
            time.sleep(2+3*i); err=e
    return "ERR %s"%err
FACTS=[("My name is Haruka Mizuno.","What is the user's name?","Mizuno"),
("I live in Sendai, but my office is in Osaka.","Which city does the user live in?","Sendai"),
("My dog is called Kinako and she is 7 years old.","What is the user's dog called?","Kinako"),
("The project codename is BLUEHERON.","What is the project codename?","BLUEHERON"),
("Our budget is 48,500 dollars and must not exceed that.","What is the budget?","48,500"),
("The deadline is March 14th, 2027.","When is the deadline?","March 14"),
("I am allergic to shellfish, so never suggest shrimp.","What is the user allergic to?","shellfish"),
("The staging server listens on port 8443.","Which port does the staging server use?","8443"),
("I prefer answers in bullet points, no more than 5 bullets.","How should answers be formatted?","bullet"),
("My colleague Daichi handles the database migration.","Who handles the database migration?","Daichi"),
("We decided to use PostgreSQL 16 instead of MySQL.","Which database did we decide on?","PostgreSQL"),
("The release branch is named rel-4.2-lts.","What is the release branch called?","rel-4.2"),
]
CHAT=["By the way, what do you think about tabs versus spaces?","Interesting. Can you explain how a hash map works in two sentences?","Thanks. Give me a tip for writing clearer commit messages.","What is the difference between a process and a thread?","Could you suggest a short name for a script that cleans logs?","Explain recursion simply.","What is a good way to learn regular expressions?","Why is the sky blue?","Summarize what a mutex does.","Give me a fun fact about octopuses."]
def conv(n_chat=2,seed=1):
    r=random.Random(seed); m=[]
    for f in FACTS:
        m.append({"role":"user","content":f[0]}); m.append({"role":"assistant","content":"Noted."})
        for _ in range(n_chat):
            q=r.choice(CHAT); m.append({"role":"user","content":q})
            m.append({"role":"assistant","content":chat([{"role":"user","content":q+" Answer in about 60 words."}],mt=300)})
    return m
if __name__=="__main__":
    m=conv(); json.dump(m,open("conv.json","w")); print(len(m),sum(len(x["content"]) for x in m))
