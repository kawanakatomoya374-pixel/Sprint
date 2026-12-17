#!/bin/sh
# builds build/sprint-opstat (x86-64): the interpreter with dynamic opcode statistics; usage: SPRINT_OPSTAT_TOP=30 build/sprint-opstat run --no-jit file.sp
SRC=$(make -pn -f Makefile 2>/dev/null | sed -n 's/^ALLSRC *:\?= *//p' | head -1)
[ -n "$SRC" ] || { echo "cannot read ALLSRC from the Makefile"; exit 1; }
make -s build/gen/bundled.c >/dev/null 2>&1
python3 - <<'PY'
import re
s=open("src/front/disasm.c").read()
out=[]
for m in re.finditer(r'case (OP_[A-Z0-9_]+): return "([A-Z0-9_]+)"',s): out.append("    {%s, \"%s\"},"%(m.group(1),m.group(2)))
h=open("src/sp.h").read()
seen=set()
for m in re.finditer(r"\b(OP_Q_[A-Z0-9_]+)\b",h):
    n=m.group(1)
    if n in seen or n.endswith(("_FIRST","_LAST")): continue
    seen.add(n); out.append("    {%s, \"%s\"},"%(n,n[3:]))
open("build/gen/opstat_names.inc","w").write("\n".join(out)+"\n")
PY
cc -O2 -Ibuild/gen -std=gnu11 -Isrc -DNDEBUG_SP -DSP_OPSTAT -o build/sprint-opstat $(echo $SRC | tr ' ' '\n' | grep '\.c$') tools/opstat/opstat.c -lm -ldl
