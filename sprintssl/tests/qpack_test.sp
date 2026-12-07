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
# ---- the dynamic table: Encoder -> Decoder with acknowledgments ----
func req(i):
    return [[":method", "GET"], [":scheme", "https"], [":authority", "example.com"], [":path", "/item/" .. to_string(i % 3)], ["user-agent", "sprint-test/1.0 (a longish value)"], ["accept", "text/html"], ["x-custom-token", "abcdefghijklmnop"], ["cookie", "session=secret" .. to_string(i)], ["content-length", to_string(i)]]
let enc = sslqpack.Encoder()
let dec = sslqpack.Decoder(4096, 16)
enc.configure(4096, 16)
let first_len = 0
let last_len = 0
let ok_all = true
for i in range(30):
    let blk = enc.encode(req(i), 4 * i)
    let ed = enc.take_out()
    let used = dec.encoder_data(ed)
    if used != len(ed):
        ok_all = false
    let got = dec.decode_section(blk, 4 * i, 65536)
    if got == nil or not same(got, req(i)):
        ok_all = false
    # the decoder's stream goes back to the encoder
    let dd = dec.take_out()
    if enc.decoder_data(dd) != len(dd):
        ok_all = false
    if i == 0:
        first_len = len(blk)
    last_len = len(blk)
check(ok_all, "dynamic table: 30 sections round trip through Encoder and Decoder")
check(last_len < first_len // 2, "dynamic table: later sections are much smaller (" .. to_string(first_len) .. " -> " .. to_string(last_len) .. " bytes)")
check(dec.table.count() > 3 and enc.table.count() == dec.table.count(), "dynamic table: both tables hold the same entries")
# a small table evicts
let e2 = sslqpack.Encoder()
let d2 = sslqpack.Decoder(256, 4)
e2.configure(256, 4)
let ok2 = true
for i in range(40):
    let hs = [[":path", "/p" .. to_string(i)], ["x-a" .. to_string(i % 5), "value-" .. to_string(i)], ["accept", "*/*"]]
    let blk = e2.encode(hs, 4 * i)
    d2.encoder_data(e2.take_out())
    let got = d2.decode_section(blk, 4 * i, 65536)
    if got == nil or not same(got, hs):
        ok2 = false
    e2.decoder_data(d2.take_out())
check(ok2 and d2.table.base > 0, "dynamic table: a 256 byte table evicts and stays consistent")
# a section that needs an insert the decoder has not seen yet blocks
let e3 = sslqpack.Encoder()
let d3 = sslqpack.Decoder(4096, 16)
e3.configure(4096, 16)
let b0 = e3.encode(req(1), 0)
let ins = e3.take_out()
d3.encoder_data(ins)
e3.decoder_data(d3.take_out())
let b1 = e3.encode(req(1), 4)
let ins1 = e3.take_out()
let d4 = sslqpack.Decoder(4096, 16)
check(d4.decode_section(b1, 4, 65536) == nil, "dynamic table: a section whose entries have not arrived is blocked")
d4.encoder_data(ins)
d4.encoder_data(ins1)
let got4 = d4.decode_section(b1, 4, 65536)
check(got4 != nil and same(got4, req(1)), "dynamic table: ... and decodes once the encoder stream catches up")
# hostile encoder streams
let badins = 0
for h in ["3fe21f", "8000", "c100"]:
    let dx = sslqpack.Decoder(4096, 16)
    try:
        dx.encoder_data(sslcore.unhex(h))
        badins += 1
    catch e:
        pass
check(badins == 0, "dynamic table: oversized capacity / bad references on the encoder stream are errors")
let e5 = sslqpack.Encoder()
let bad_ack = false
try:
    e5.decoder_data([0x83])
    bad_ack = true
catch e:
    pass
check(not bad_ack, "dynamic table: an acknowledgment for a section never sent is an error")
print(fails == 0)
