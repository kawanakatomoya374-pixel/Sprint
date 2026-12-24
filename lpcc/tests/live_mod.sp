import lpcc
import time
let v1 = "#include <stdio.h>\n#include <unistd.h>\nstruct S { int tick; };\nint main(void){ struct S *s = live_state(sizeof *s); for (int i = 0; i < 3; i++) { s->tick++; printf(\"v1 tick %d\\n\", s->tick); fflush(stdout); usleep(1000); } for (;;) usleep(10000); return 0; }\n"
let v2 = "#include <stdio.h>\nstruct S { int tick; };\nint main(void){ struct S *s = live_state(sizeof *s); s->tick += 100; printf(\"v2 tick %d\\n\", s->tick); fflush(stdout); for (;;) ; return 0; }\n"
let h = lpcc.live_start(v1, "a.c")
time.sleep(0.3)
try:
    lpcc.live_reload(h, "int main(void){ syntax error", "bad.c")
catch e:
    print("kept v1 running after a compile error:", lpcc.live_wait(h) == -1)
lpcc.live_reload(h, v2, "b.c")
time.sleep(0.3)
print("running:", lpcc.live_wait(h) == -1)
lpcc.live_stop(h)
print("stopped")
