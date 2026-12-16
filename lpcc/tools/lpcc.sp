# lpcc: the command line of LPCC, the Low Power C Compiler.
#   sprint run --allow-read=. --allow-write=DIR lpcc/tools/lpcc.sp prog.c -o prog   (-c: relocatable object, -Idir: include path)
import lpcc
import sys
import fs

let a = sys.args
let src = nil
let outp = "a.out"
let asmp = nil
let objmode = false
let dirs = [""]
func rd(p):
    try:
        return fs.read_file(p)
    catch e:
        return nil
let i = 0
while i < len(a):
    if a[i] == "-o" and i + 1 < len(a):
        outp = a[i + 1]
        i += 2
    elif a[i] == "-S" and i + 1 < len(a):
        asmp = a[i + 1]
        i += 2
    elif a[i] == "-c":
        objmode = true
        i += 1
    elif a[i].starts_with("-I"):
        dirs.append(a[i].slice(2, len(a[i])) if len(a[i]) > 2 else "")
        i += 1
    else:
        src = a[i]
        i += 1
if src == nil:
    print("usage: lpcc prog.c [-o out] [-c] [-Idir]")
    sys.exit(2)
if src.contains("/"):
    let parts = src.split("/")
    parts.pop()
    dirs.append(parts.join("/"))
try:
    let r = lpcc.compile(fs.read_file(src), src, {read: rd, dirs: dirs, obj: objmode})
    fs.write_bytes(outp, r.elf)
    if asmp != nil:
        fs.write_file(asmp, "# LPCC emits machine code directly; no assembly is produced\n")
catch e:
    print("lpcc: " .. src .. ": " .. e.message)
    sys.exit(1)
