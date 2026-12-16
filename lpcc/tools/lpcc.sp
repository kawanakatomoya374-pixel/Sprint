# lpcc: the command line of LPCC, the Low Power C Compiler (the compiler itself is the native module `lpcc`, lpcc/cc/lpcc.c).
#   sprint run --allow-read=. --allow-write=DIR lpcc/tools/lpcc.sp prog.c -o prog   (-c: relocatable object, -Idir: include path)
import lpcc
import sys
import fs

let a = sys.args
let src = nil
let outp = "a.out"
let objmode = false
let dirs = []
let level = 1
let i = 0
while i < len(a):
    if a[i] == "-o" and i + 1 < len(a):
        outp = a[i + 1]
        i += 2
    elif a[i] == "-c":
        objmode = true
        i += 1
    elif a[i] == "-O0":
        level = 0
        i += 1
    elif a[i].starts_with("-O"):
        level = 1
        i += 1
    elif a[i] == "-mavx2" or a[i] == "-march=native":
        level = 2
        i += 1
    elif a[i].starts_with("-fsanitize="):
        level = -1
        i += 1
    elif a[i].starts_with("-I"):
        dirs.append(a[i].slice(2, len(a[i])))
        i += 1
    else:
        src = a[i]
        i += 1
if src == nil:
    print("usage: lpcc prog.c [-o out] [-c] [-Idir] [-O0|-O1] [-mavx2] [-fsanitize=undefined]")
    sys.exit(2)
try:
    let r = lpcc.compile(fs.read_file(src), src, objmode, dirs.join(":"), level)
    fs.write_bytes(outp, r.elf)
catch e:
    print("lpcc: " .. src .. ": " .. e.message)
    sys.exit(1)
