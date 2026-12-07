# QUIC packet layer against vectors made by python's cryptography; RFC 9001 appendix A.1 Initial keys; RFC 9000 packet-number decoding
#   sprint run --allow-read=sprintssl/tests sprintssl/tests/quic_test.sp
import fs
import sslcore
import sslquic

let fails = 0
func check(ok, what):
    print(("ok   " if ok else "FAIL ") .. what)
    if not ok:
        fails += 1

# RFC 9001 A.1
let k = sslquic.initial_keys(sslcore.unhex("8394c8f03e515708"))
check(sslcore.hex(k.client.key) == "1f369613dd76d5467730efcbe3b1a22d" and sslcore.hex(k.client.iv) == "fa044b2f42a3fd3b46fb255c" and sslcore.hex(k.client.hp) == "9f50449e04a0e810283a1e9933adedd2", "RFC 9001 A.1 client Initial keys")
check(sslcore.hex(k.server.key) == "cf3a5331653c364c88f0f379b6067e37" and sslcore.hex(k.server.iv) == "0ac1493ca1905853b0bba03e" and sslcore.hex(k.server.hp) == "c206b8d9b9f0f37644430b490eeaa314", "RFC 9001 A.1 server Initial keys")
check(sslquic.decode_pn(0xa82f30ea, 0x9b32, 16) == 0xa82f9b32, "RFC 9000 A.3 packet number decoding")
check(sslcore.hex(sslcore.concat([sslquic.varint(494878333)])) == "9d7f3e7d" and sslcore.hex(sslcore.concat([sslquic.varint(15293)])) == "7bbd" and sslquic.read_varint(sslcore.unhex("c2197c5eff14e88c"), 0)[0] == 151288809941952652, "RFC 9000 A.1 variable-length integers")

let vecs = sslcore.to_str(fs.read_bytes("sprintssl/tests/data/quic/vectors.txt")).split("\n")
let n = 0
let good = 0
for line in vecs:
    if len(line) < 10:
        continue
    let f = line.split(" ")
    n += 1
    let keys = nil
    let kind = "aes"
    if f[0] == "initial":
        let ik = sslquic.initial_keys(sslcore.unhex(f[1]))
        keys = ik.client if f[2] == "client" else ik.server
    else:
        keys = sslquic.keys_from_secret(256, sslcore.unhex(f[1]), 32)
        kind = "chacha" if f[0] == "chacha256" else "aes"
    let pn = to_int(f[3])
    let hdr = sslcore.unhex(f[4])
    let payload = sslcore.concat([[]]) if f[5] == "-" else sslcore.unhex(f[5])
    let want = sslcore.unhex(f[6])
    let got = sslquic.protect(keys, kind, pn, hdr, payload)
    let ok = sslcore.eq(got, want)
    # and back
    let pn_len = to_int(f[7])
    let r = sslquic.unprotect(keys, kind, want, len(hdr) - pn_len, pn - 1 if pn > 0 else -1)
    if ok:
        ok = r != nil and r.pn == pn and sslcore.eq(r.header, hdr) and sslcore.eq(r.payload.slice(0, len(payload)), payload)
    if ok:
        good += 1
    else:
        print("FAIL vector " .. to_string(n) .. ": " .. f[0])
check(good == n and n > 0, "protect / unprotect match " .. to_string(n) .. " independent vectors (" .. to_string(good) .. ")")
print(fails == 0)
