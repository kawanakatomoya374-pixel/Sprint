# lpcc: the command line of LPCC, the Low Power C Compiler.
#   sprint run --allow-read=. --allow-write=DIR lpcc/tools/lpcc.sp prog.c -o prog [-S prog.s]
import lpcc
import sys
import fs

let a = sys.args
let src = nil
let outp = "a.out"
let asmp = nil
let i = 0
while i < len(a):
    if a[i] == "-o" and i + 1 < len(a):
        outp = a[i + 1]
        i += 2
    elif a[i] == "-S" and i + 1 < len(a):
        asmp = a[i + 1]
        i += 2
    else:
        src = a[i]
        i += 1
if src == nil:
    print("usage: lpcc prog.c [-o out] [-S out.s]")
    sys.exit(2)
try:
    let r = lpcc.compile(fs.read_file(src), src)
    fs.write_bytes(outp, r.elf)
    if asmp != nil:
        fs.write_file(asmp, "# LPCC emits machine code directly; no assembly is produced\n")
catch e:
    print("lpcc: " .. src .. ": " .. e.message)
    sys.exit(1)
