import subprocess, sys, os, json
import think_eval as tk
MODEL=sys.argv[1]; levels=[int(x) for x in sys.argv[2:]]
BIN="/tmp/lcpp/opt/bin/llama-completion-avx2"
def gen(system,user,n):
    p="<|im_start|>system\n%s<|im_end|>\n<|im_start|>user\n%s<|im_end|>\n<|im_start|>assistant\n"%(system,user)
    r=subprocess.run([BIN,"-m",MODEL,"-p",p,"-n",str(n),"-c","2048","-t","4","-fa","on","-ctk","q5_1","-ctv","q5_1","--no-warmup","-no-cnv","--no-display-prompt","--temp","0.3","--top-k","40","-r","<|im_end|>"],capture_output=True,text=True,timeout=600)
    return r.stdout.replace("[end of text]","")
P=tk.problems(60,int(os.environ.get("SEED","7")))[:24]
for lv in levels:
    sysm=tk.OFF if lv==0 else tk.think_prompt(lv); mt=700
    ok=0; tot=0
    for q,v in P:
        t=gen(sysm,q,mt); x=tk.last_num(t); ok+= (x is not None and abs(x-v)<1e-6); tot+=len(t)
    print(os.path.basename(MODEL),"level",lv,"correct %d/%d"%(ok,len(P)),"avg chars",tot//len(P),flush=True)
