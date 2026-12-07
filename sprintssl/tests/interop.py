#!/usr/bin/env python3
"""Interop: the Sprint TLS client (interop/client.sp, over a stdin/stdout hex bridge) against python's ssl (OpenSSL) as the server, in several configurations.
usage: python3 interop.py [path/to/sprint]    (run from the Sprint tree root)"""
import os, random, ssl, subprocess, sys, threading
root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sprint = sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, "build", "sprint")
data = os.path.join(root, "sprintssl", "tests", "data", "interop")
def ignorable(chunk, off, v12=False):
    """a flip that TLS 1.3 clients must ignore: the middlebox-compatibility ChangeCipherSpec record (type 20) and the legacy version of a plain record"""
    pos = 0
    while pos + 5 <= len(chunk):
        n = 5 + int.from_bytes(chunk[pos + 3:pos + 5], "big")
        if chunk[pos] == 20 and pos <= off < pos + n: return True
        if (chunk[pos] in (22, 20) or v12) and pos + 1 <= off < pos + 3: return True      # legacy record version (TLS 1.2 does not authenticate it)
        if chunk[pos] == 22 and pos + 5 <= off < pos + n and chunk[pos + 5] == 2 and off in range(pos + 5 + 4 + 2 + 32, pos + 5 + 4 + 2 + 32 + 1 + chunk[pos + 5 + 4 + 2 + 32]): return True   # the echoed session id (TLS 1.2)
        pos += n
    return False
def serve(cert, key, version=None, groups=None, alpn=None, ciphers=None, host="interop.test", rootpem="root.pem", client_alpn="-", offer="-", corrupt=None, mode="-", client_cert="-", require_client=False):
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(os.path.join(data, cert), os.path.join(data, key))
    if require_client:
        ctx.verify_mode = ssl.CERT_REQUIRED; ctx.load_verify_locations(cafile=os.path.join(data, "clientca.pem"))
    if version: ctx.minimum_version = ctx.maximum_version = version
    if groups: ctx.set_ecdh_curve(groups)
    if alpn: ctx.set_alpn_protocols(alpn)
    if ciphers: ctx.set_ciphers(ciphers)
    def fresh():
        i, o = ssl.MemoryBIO(), ssl.MemoryBIO()
        return i, o, ctx.wrap_bio(i, o, server_side=True)
    inc, out, s = fresh()
    reused = []
    p = subprocess.Popen([sprint, "run", "--allow-read=" + os.path.join(root, "sprintssl"), os.path.join(root, "sprintssl", "tests", "interop", "client.sp")],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1, cwd=root)
    p.stdin.write(f"{os.path.join(data, rootpem)}\n{host}\n{client_alpn}\n{offer}\n{mode}\n{client_cert}\n"); p.stdin.flush()
    nth = [0]; applied = [False]
    timer = threading.Timer(60, p.kill); timer.start()
    handshook = False; served = False; result = None; err = None
    def pump():
        nonlocal handshook, served, err
        try:
            if not handshook:
                s.do_handshake(); handshook = True
            if handshook:
                try:
                    req = s.read(4096)
                    if req:
                        body = b"hello from python " + (s.selected_alpn_protocol() or "").encode()
                        s.write(b"HTTP/1.0 200 OK\r\nContent-Length: %d\r\n\r\n" % len(body) + body); served = True
                except ssl.SSLWantReadError: pass
        except ssl.SSLWantReadError: pass
        except ssl.SSLError as e: err = str(e)
    for line in p.stdout:
        line = line.rstrip("\n")
        if line == "CONN":
            if handshook: reused.append(s.session_reused)
            inc, out, s = fresh(); handshook = False; served = False
        elif line.startswith("W "):
            if os.environ.get("INTEROP_DEBUG"): print("C->S", len(line) // 2 - 1, line[2:80])
            inc.write(bytes.fromhex(line[2:])); pump()
        elif line == "N":
            d = out.read()
            if corrupt and d:
                nth[0] += 1
                if nth[0] == corrupt[0]:
                    b = bytearray(d); b[corrupt[1] % len(b)] ^= corrupt[2]; d = bytes(b); off = corrupt[1] % len(d); applied[0] = not ignorable(d, off, version == ssl.TLSVersion.TLSv1_2)
            p.stdin.write(("D " + d.hex() if d else "T") + "\n"); p.stdin.flush()
        elif line.startswith("RESULT"):
            result = line; break
    timer.cancel(); p.kill(); p.wait()
    return result, err, applied[0], (s.cipher()[0] if handshook else None) + (" reused" if s.session_reused else "") if handshook else None
CASES = [
    ("default (X25519)",              dict(cert="ec.pem", key="ec.key")),
    ("only P-256 -> HelloRetryRequest", dict(cert="ec.pem", key="ec.key", groups="prime256v1")),
    ("only P-521 -> HelloRetryRequest", dict(cert="ec.pem", key="ec.key", groups="secp521r1")),
    ("only P-384 -> HelloRetryRequest", dict(cert="ec.pem", key="ec.key", groups="secp384r1")),
    ("RSA certificate",               dict(cert="rsa.pem", key="rsa.key")),
    ("Ed25519 certificate",           dict(cert="ed.pem", key="ed.key")),
    ("ALPN h2/http1.1",               dict(cert="ec.pem", key="ec.key", alpn=["http/1.1", "h2"], client_alpn="http/1.1")),
    ("ChaCha20-Poly1305",             dict(cert="ec.pem", key="ec.key", offer="4867")),
    ("AES-128-GCM-SHA256",            dict(cert="ec.pem", key="ec.key", offer="4865")),
    ("TLS 1.2 ECDHE-ECDSA AES-128-GCM", dict(cert="ec.pem", key="ec.key", version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256")),
    ("TLS 1.2 ECDHE-ECDSA AES-256-GCM", dict(cert="ec.pem", key="ec.key", version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-ECDSA-AES256-GCM-SHA384")),
    ("TLS 1.2 ECDHE-ECDSA ChaCha20",    dict(cert="ec.pem", key="ec.key", version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-ECDSA-CHACHA20-POLY1305")),
    ("TLS 1.2 ECDHE-RSA AES-128-GCM",   dict(cert="rsa.pem", key="rsa.key", version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-RSA-AES128-GCM-SHA256")),
    ("TLS 1.2 ECDHE-RSA AES-256-GCM",   dict(cert="rsa.pem", key="rsa.key", version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-RSA-AES256-GCM-SHA384")),
    ("TLS 1.2 ECDHE-RSA ChaCha20",      dict(cert="rsa.pem", key="rsa.key", version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-RSA-CHACHA20-POLY1305")),
    ("TLS 1.2 with P-521 key exchange", dict(cert="ec.pem", key="ec.key", version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256", groups="secp521r1")),
    ("TLS 1.2 with P-384 key exchange", dict(cert="ec.pem", key="ec.key", version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256", groups="secp384r1")),
    ("TLS 1.2 with P-256 key exchange", dict(cert="ec.pem", key="ec.key", version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256", groups="prime256v1")),
    ("TLS 1.2 ALPN",                    dict(cert="ec.pem", key="ec.key", version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256", alpn=["http/1.1"], client_alpn="http/1.1")),
    ("TLS 1.2 wrong host is refused",   dict(cert="ec.pem", key="ec.key", version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256", host="other.example"), "error"),
    ("TLS 1.3 resumption (PSK)",       dict(cert="ec.pem", key="ec.key", mode="resume"), "ok", " reused"),
    ("TLS 1.3 resumption after HelloRetryRequest", dict(cert="ec.pem", key="ec.key", groups="prime256v1", mode="resume"), "ok", " reused"),
    ("TLS 1.2 ticket resumption (ECDSA)", dict(cert="ec.pem", key="ec.key", version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256", mode="resume"), "ok", " reused"),
    ("TLS 1.2 ticket resumption (RSA, ChaCha20)", dict(cert="rsa.pem", key="rsa.key", version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-RSA-CHACHA20-POLY1305", mode="resume"), "ok", " reused"),
    ("TLS 1.3 KeyUpdate (both directions)", dict(cert="ec.pem", key="ec.key", mode="keyupdate")),
    ("client certificate ECDSA P-256 (TLS 1.3)", dict(cert="ec.pem", key="ec.key", client_cert="ec256", require_client=True)),
    ("client certificate ECDSA P-384 (TLS 1.3)", dict(cert="ec.pem", key="ec.key", client_cert="ec384", require_client=True)),
    ("client certificate Ed25519 (TLS 1.3)", dict(cert="ec.pem", key="ec.key", client_cert="ed", require_client=True)),
    ("client certificate ECDSA P-256 (TLS 1.2)", dict(cert="ec.pem", key="ec.key", client_cert="ec256", require_client=True, version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256")),
    ("client certificate Ed25519 (TLS 1.2)", dict(cert="ec.pem", key="ec.key", client_cert="ed", require_client=True, version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256")),
    ("client certificate RSA (TLS 1.3, RSA-PSS)", dict(cert="ec.pem", key="ec.key", client_cert="rsa", require_client=True)),
    ("client certificate RSA (TLS 1.2)", dict(cert="ec.pem", key="ec.key", client_cert="rsa", require_client=True, version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256")),
    ("a missing client certificate is refused", dict(cert="ec.pem", key="ec.key", require_client=True), "error"),
    ("wrong host name is refused",    dict(cert="ec.pem", key="ec.key", host="other.example"), "error"),
]
bad = 0
for c in CASES:
    name, kw = c[0], c[1]; want = c[2] if len(c) > 2 else "ok"; need = c[3] if len(c) > 3 else None
    res, err, _, cip = serve(**kw)
    good = res is not None and res.startswith("RESULT " + want)
    if want == "ok": good = good and " 200 " in res
    if need: good = good and need in (cip or "")
    print(("ok   " if good else "FAIL ") + name, "->", res, cip or "", err or "")
    bad += not good
# corrupted server flights: every mutation must end in a clean TLS error (never success, a crash or a hang)
rng = random.Random(7)
for i in range(int(os.environ.get("INTEROP_FUZZ", "40"))):
    mut = (rng.randint(1, 4), rng.randrange(4096), rng.randint(1, 255))
    kw12 = dict(version=ssl.TLSVersion.TLSv1_2, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256") if i % 2 else {}
    res, err, applied, _ = serve(cert="ec.pem", key="ec.key", corrupt=mut, **kw12)
    good = res is not None and (res.startswith("RESULT error <ETLS") or not applied)
    if not good: print("FAIL corrupt", mut, res); bad += 1
print(f"corrupted flights: {40 if 'INTEROP_FUZZ' not in os.environ else os.environ['INTEROP_FUZZ']} cases done")
print("interop:", "all passed" if not bad else f"{bad} failed"); sys.exit(1 if bad else 0)
