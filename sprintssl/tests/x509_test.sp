# X.509: parsing, chain validation (ECDSA root -> RSA intermediate -> ECDSA P-384 leaf; RSA root; Ed25519), names, dates. Run from the SprintSSL folder or the Sprint tree:
#   sprint run sprintssl/tests/x509_test.sp
import fs
import sslcore
import sslx509 as x509

const DIR = "sprintssl/tests/data/"
let fails = 0
func check(ok, what):
    print(("ok   " if ok else "FAIL ") .. what)
    if not ok:
        fails += 1

func load(name):
    let out = []
    for der in x509.pem_certs(sslcore.to_str(fs.read_bytes(DIR .. name))):
        out.append(x509.parse(der))
    return out

let a = load("chainA.pem")
let ra = load("rootA.pem")
let b = load("chainB.pem")
let rb = load("rootB.pem")
let c = load("chainC.pem")
let rc = load("rootC.pem")
let now = 1900000000        # 2030-03-17

check(len(a) == 2 and a[0].cn == "leaf.test" and a[1].cn == "Test Intermediate RSA", "parse: names and the number of certificates")
check(a[1].ca and a[1].path_len == 0 and not a[0].ca, "parse: basic constraints")
check(a[0].san_dns.join(",") == "leaf.test,*.wild.test" and len(a[0].san_ip) == 1, "parse: subject alternative names")
check(a[0].not_before == 1704067200 and a[0].not_after == 2492841600 or a[0].not_after > a[0].not_before, "parse: validity dates")
check(x509.signed_by(a[1], ra[0]), "RSA-SHA384 intermediate signed by the ECDSA P-256 root")
check(x509.signed_by(a[0], a[1]), "ECDSA P-384 leaf signed by the RSA intermediate (RSA-SHA256)")
check(not x509.signed_by(a[0], ra[0]), "the leaf is not signed by the root directly")
check(x509.verify_chain(a, ra, "leaf.test", now) == nil, "chain A verifies for leaf.test")
check(x509.verify_chain(a, ra, "x.wild.test", now) == nil, "wildcard names match one label")
check(x509.verify_chain(a, ra, "a.b.wild.test", now) != nil, "a wildcard does not match two labels")
check(x509.verify_chain(a, ra, "10.0.2.2", now) == nil, "an IP address is matched against the IP SANs")
check(x509.verify_chain(a, ra, "evil.test", now) != nil, "a wrong host name is refused")
check(x509.verify_chain(a, rb, "leaf.test", now) != nil, "an untrusted root is refused")
check(x509.verify_chain(a.slice(0, 1), ra, "leaf.test", now) != nil, "a missing intermediate is refused")
check(x509.verify_chain(a, ra, "leaf.test", 100) != nil, "a certificate that is not valid yet is refused")
check(x509.verify_chain(a, ra, "leaf.test", 2600000000) != nil, "an expired certificate is refused")
check(x509.verify_chain(b, rb, "rsa.test", now) == nil, "chain B (RSA 3072 root, RSA 2048 leaf) verifies")
check(x509.verify_chain(c, rc, "srv.test", now) == nil, "chain C (Ed25519) verifies")
check(x509.verify_chain(c, rc, "localhost", now) == nil, "chain C verifies for localhost")
let old = load("expired.pem")
check(x509.verify_chain(old, rc, "old.test", now) != nil, "an expired Ed25519 leaf is refused")
check(x509.verify_chain(old, rc, "old.test", nil) == nil, "with now = nil the dates are not checked")
# a certificate with one flipped bit in the signed part is refused
let bad = c[0].der.copy()
bad[len(bad) - 5] = bad[len(bad) - 5] ^ 1
let badc = x509.parse(bad)
check(x509.verify_chain([badc], rc, "srv.test", now) != nil, "a corrupted signature is refused")

# ---- chain policy: EKU, key usage, critical extensions, name constraints, CA flags, path length (data/policy.pem, see gen_x509_cases.py) ----
let pol = {}
let txt = sslcore.to_str(fs.read_bytes(DIR .. "policy.pem"))
let label = nil
for block in txt.split("# "):
    let nl = block.find("\n", 0)
    if nl < 0:
        continue
    let ders = x509.pem_certs(block)
    if len(ders) == 1:
        pol[block.slice(0, nl)] = x509.parse(ders[0])
let proot = [pol["root"]]
func pv(chain, host):
    return x509.verify_chain(chain, proot, host, now)
check(pv([pol["good"]], "good.test") == nil, "policy: the baseline leaf verifies")
check(pv([pol["clientonly"]], "good.test") != nil, "policy: a client-auth-only certificate is refused")
check(pv([pol["serveronly"]], "good.test") == nil, "policy: a serverAuth certificate is accepted")
check(pv([pol["nosign"]], "good.test") != nil, "policy: a certificate without digitalSignature is refused")
check(pv([pol["unknowncrit"]], "good.test") != nil, "policy: an unknown critical extension is refused")
check(pv([pol["unknownnoncrit"]], "good.test") == nil, "policy: an unknown non-critical extension is ignored")
check(not x509.name_matches("*.com", "evil.com"), "policy: a wildcard directly under a TLD matches nothing")
check(pv([pol["tldwild"]], "evil.com") != nil, "policy: *.com does not verify evil.com")
let nc = [pol["nc_ca"]]
check(pv([pol["nc_ok"], pol["nc_ca"]], "www.example.test") == nil, "name constraints: a name inside the permitted subtree")
check(pv([pol["nc_outside"], pol["nc_ca"]], "www.other.test") != nil, "name constraints: a name outside is refused")
check(pv([pol["nc_excluded"], pol["nc_ca"]], "x.bad.example.test") != nil, "name constraints: an excluded subtree is refused")
check(pv([pol["nc_ip_ok"], pol["nc_ca"]], "10.1.2.3") == nil, "name constraints: an IP inside the permitted range")
check(pv([pol["nc_ip_out"], pol["nc_ca"]], "10.2.2.3") != nil, "name constraints: an IP outside is refused")
check(pv([pol["under_notca"], pol["notca"]], "good.test") != nil, "policy: a certificate issued by a non-CA is refused")
check(pv([pol["under_subca"], pol["subca"], pol["p0"]], "good.test") != nil, "policy: path length 0 forbids a second CA")
check(len(x509.pem_certs("-----BEGIN CERTIFICATE-----\n!!!!\n-----END CERTIFICATE-----\n" .. txt)) > 0, "PEM: a damaged block does not hide the others")
print(fails == 0)
