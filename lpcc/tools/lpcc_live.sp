# lpcc_live: live coding. Runs a C program and reloads it whenever the file changes (a compile error keeps the old version running).
#   sprint run --allow-asm --allow-read=. lpcc/tools/lpcc_live.sp prog.c
# Keep the state that must survive a reload in a block from live_state(size) (see lpcc/README.md).
import lpcc
import sys
import fs
import time

if len(sys.args) < 1:
    print("usage: lpcc_live prog.c")
    sys.exit(2)
let path = sys.args[0]
let src = fs.read_file(path)
let h = lpcc.live_start(src, path)
print("lpcc_live: running " .. path .. " (stop with ctrl-c)")
while lpcc.live_wait(h) == -1:
    time.sleep(0.2)
    let now = fs.read_file(path)
    if now != src:
        src = now
        try:
            lpcc.live_reload(h, src, path)
            print("lpcc_live: reloaded")
        catch e:
            print("lpcc_live: " .. e.message)
lpcc.live_stop(h)
