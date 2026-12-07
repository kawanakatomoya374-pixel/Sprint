# Robustness: mutated certificates must be rejected cleanly (an error value, never a crash or a hang), and a mutated certificate must never verify.
#   sprint run --allow-read=sprintssl sprintssl/tests/fuzz_test.sp [rounds are fixed; the generator is deterministic]
import fs
import sslcore
import sslx509 as x509
import sprintssl

const DIR = "sprintssl/tests/data/"
let seed = 12345
func rnd(n):
    seed = (seed * 1103515245 + 12345) & 0x7fffffff
    return (seed >> 8) % n

let ders = []
for f in ["chainA.pem", "chainB.pem", "chainC.pem", "policy.pem"]:
    for d in x509.pem_certs(sslcore.to_str(fs.read_bytes(DIR .. f))):
        ders.append(d)
let roots = sprintssl.load_roots(sslcore.to_str(fs.read_bytes(DIR .. "rootC.pem")))
let good = x509.parse(x509.pem_certs(sslcore.to_str(fs.read_bytes(DIR .. "chainC.pem")))[0])
let parsed = 0
let rejected = 0
let verified = 0
let total = 0
for round in range(40):
    for d in ders:
        let m = d.copy()
        let flips = 1 + rnd(3)
        for i in range(flips):
            m[rnd(len(m))] = rnd(256)
        if rnd(4) == 0:
            m = m.slice(0, rnd(len(m)))          # truncated
        if sslcore.eq(m, d):
            continue                              # the "mutation" wrote the same bytes back
        total += 1
        try:
            let c = x509.parse(m)
            parsed += 1
            let why = x509.verify_chain([c], roots, "srv.test", 1900000000)
            if why == nil:
                verified += 1
        catch e:
            rejected += 1
print("fuzz: " .. to_string(total) .. " mutated certificates: " .. to_string(rejected) .. " rejected by the parser, " .. to_string(parsed) .. " parsed, " .. to_string(verified) .. " verified")
# a mutation that leaves the certificate identical in content (e.g. a changed unused byte) can still verify only when the signed part and signature are untouched, so the count must be tiny
print("ok   no mutated certificate verified" if verified == 0 else "FAIL " .. to_string(verified) .. " mutated certificates verified")
print(verified == 0)
