# QPACK (static table only): pylsqpack-generated field sections, round trip, hostile input
#   sprint run --allow-read=sprintssl/tests sprintssl/tests/qpack_test.sp
import fs
import sslcore
import sslqpack

let fails = 0
func check(ok, what):
    print(("ok   " if ok else "FAIL ") .. what)
    if not ok:
        fails += 1
func same(a, b):
    if len(a) != len(b):
        return false
    for i in range(len(a)):
        if a[i][0] != b[i][0] or a[i][1] != b[i][1]:
            return false
    return true
let n = 0
for line in sslcore.to_str(fs.read_bytes("sprintssl/tests/data/quic/qpack.txt")).split("\n"):
    if len(line) == 0:
        continue
    n += 1
    let f = line.split("\t")
    let want = []
    let i = 1
    while i + 1 < len(f):
        want.append([f[i], f[i + 1]])
        i += 2
    let got = sslqpack.decode(sslcore.unhex(f[0]))
    check(same(got, want), "decode pylsqpack section " .. to_string(n))
    check(same(sslqpack.decode(sslqpack.encode(want)), want), "round trip " .. to_string(n))
let bad = 0
for h in ["0100c1", "000010", "0000", "00005f", "0000ff", "00002f"]:
    try:
        sslqpack.decode(sslcore.unhex(h))
        bad += 1
    catch e:
        pass
check(bad == 1, "dynamic references and truncation rejected (the empty section is fine)")
print(fails == 0)
