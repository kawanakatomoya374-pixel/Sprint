#!/usr/bin/env python3
"""Interop with independent TLS implementations over TCP: BearSSL (brssl server) and Go's crypto/tls (interop/goserver.go); the Sprint client talks through the same stdin/stdout bridge.
usage: python3 interop_tcp.py [--brssl /path/to/brssl] [--goserver /path/to/goserver] [--sprint path]     (each peer is skipped when not given; build brssl from BearSSL 0.6 with
`make`, goserver with `GO111MODULE=off go build interop/goserver.go`)"""
import os, socket, subprocess, sys, threading, time
root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
def opt(name):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else None
brssl, goserver, goh2, ossl = opt("--brssl"), opt("--goserver"), opt("--goh2"), opt("--openssl")
sprint = opt("--sprint") or os.path.join(root, "build", "sprint")
if not (brssl and os.path.exists(brssl)) and not (goserver and os.path.exists(goserver)) and not (goh2 and os.path.exists(goh2)) and not (ossl and os.path.exists(ossl)): print("interop_tcp: no peer binaries given, skipped"); sys.exit(0)
data = os.path.join(root, "sprintssl", "tests", "data", "interop")
port = 14433
def case(name, cert, key, cs=None, vmax="TLS12", host="interop.test", want="ok", alpn=None, client_alpn="-", client_cert="-", ca=None, anon=False,
         peer="bear", go=None, mode="-", offer="-", need=None, server_need=None, vmin=None, env_extra=None):
    if peer == "bear":
        cmd = [brssl, "server", "-q", "-p", str(port), "-cert", os.path.join(data, cert), "-key", os.path.join(data, key), "-vmax", vmax, "-mono"] + (["-vmin", vmin] if vmin else [])
        if cs: cmd += ["-cs", cs]
        if alpn: cmd += ["-alpn", alpn]
        if ca: cmd += ["-CA", os.path.join(data, ca)] + (["-anon_ok"] if anon else [])
        stdin = subprocess.PIPE
    elif peer == "ossl":
        cmd = [ossl, "s_server", "-accept", str(port), "-cert", os.path.join(data, cert), "-cert_chain", os.path.join(data, cert), "-key", os.path.join(data, key)] + (["-tls1_3"] if mode != "legacy" else []) + ["-cert_comp", "-www"] + ([] if (os.environ.get("OSSL_DBG") or "-early_data" in (go or [])) else ["-quiet"]) + (["-msg"] if os.environ.get("OSSL_DBG") else []) + (go or [])
        stdin = subprocess.PIPE
    elif peer == "goh2":
        cmd = [goh2, "server", "-port", str(port), "-cert", os.path.join(data, cert), "-key", os.path.join(data, key)]
        stdin = None
    else:
        cmd = [goserver, "-port", str(port), "-cert", os.path.join(data, cert), "-key", os.path.join(data, key)]
        for k, v in (go or {}).items(): cmd += ["-" + k, v]
        if ca: cmd += ["-clientca", os.path.join(data, ca)]
        if alpn: cmd += ["-alpn", alpn]
        stdin = None
    env = dict(os.environ)
    env.update(env_extra or {})
    if peer == "ossl": env["LD_LIBRARY_PATH"] = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(ossl))), "lib")
    srv = subprocess.Popen(cmd, stdin=stdin, stdout=subprocess.PIPE, stderr=(open("/tmp/claude-0/s/233515370875/scratchpad/ossl.err","wb") if (os.environ.get("OSSL_DBG") or os.environ.get("GO_DBG")) else subprocess.PIPE), env=env)
    time.sleep(0.4)
    got = bytearray()
    seen = bytearray()
    def feed():          # BearSSL's brssl is a terminal: answer the HTTP request that shows up on its stdout
        while True:
            b = srv.stdout.read1(4096)
            if not b: return
            if os.environ.get("OSSL_DBG"): open("/tmp/claude-0/s/233515370875/scratchpad/ossl.out", "ab").write(b)
            if peer == "ossl": seen.extend(b)
            if peer != "bear": continue
            got.extend(b)
            if b"\r\n\r\n" in got:
                srv.stdin.write(b"HTTP/1.0 200 OK\r\nContent-Length: 7\r\n\r\nhello\r\n"); srv.stdin.flush(); got.clear()
    threading.Thread(target=feed, daemon=True).start()
    def open_conn(): return socket.create_connection(("127.0.0.1", port))
    sock = open_conn(); first = True
    p = subprocess.Popen([sprint, "run", "--allow-read=" + os.path.join(root, "sprintssl"), os.path.join(root, "sprintssl", "tests", "interop", "client.sp")],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1, cwd=root)
    p.stdin.write(f"{os.path.join(data, 'root.pem')}\n{host}\n{client_alpn}\n{offer}\n{mode}\n{client_cert}\n"); p.stdin.flush()
    timer = threading.Timer(60, p.kill); timer.start()
    result = None
    for line in p.stdout:
        line = line.rstrip("\n")
        if line == "CONN":
            if first: first = False
            else: sock.close(); sock = open_conn()
        elif line.startswith("W "): sock.sendall(bytes.fromhex(line[2:]))
        elif line == "N":
            sock.settimeout(1.0)
            try:
                d = sock.recv(16384)
                p.stdin.write(("D " + d.hex() if d else "C") + "\n")
            except socket.timeout: p.stdin.write("T\n")
            except OSError: p.stdin.write("C\n")
            p.stdin.flush()
        elif line.startswith("RESULT"): result = line; break
    timer.cancel(); p.kill(); p.wait(); sock.close(); srv.kill(); srv.wait()
    good = result is not None and result.startswith("RESULT " + want) and (want != "ok" or " 200 " in result)
    if need: good = good and need in result
    if server_need: good = good and server_need.encode() in bytes(seen)
    print(("ok   " if good else "FAIL ") + name, "->", result)
    time.sleep(0.2)
    return good
bear = [
    case("BearSSL TLS 1.2 ECDHE-ECDSA AES-128-GCM", "ec.pem", "ec.key", "ECDHE_ECDSA_WITH_AES_128_GCM_SHA256"),
    case("BearSSL TLS 1.2 ECDHE-ECDSA AES-256-GCM", "ec.pem", "ec.key", "ECDHE_ECDSA_WITH_AES_256_GCM_SHA384"),
    case("BearSSL TLS 1.2 ECDHE-ECDSA ChaCha20", "ec.pem", "ec.key", "ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256"),
    case("BearSSL TLS 1.2 ECDHE-RSA AES-128-GCM", "rsa.pem", "rsa.key", "ECDHE_RSA_WITH_AES_128_GCM_SHA256"),
    case("BearSSL TLS 1.2 ECDHE-RSA ChaCha20", "rsa.pem", "rsa.key", "ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256"),
    case("BearSSL TLS 1.2 ALPN", "ec.pem", "ec.key", "ECDHE_ECDSA_WITH_AES_128_GCM_SHA256", alpn="http/1.1", client_alpn="http/1.1"),
    case("BearSSL TLS 1.2 wrong host is refused", "ec.pem", "ec.key", "ECDHE_ECDSA_WITH_AES_128_GCM_SHA256", host="other.example", want="error"),
    case("BearSSL TLS 1.2 client certificate", "ec.pem", "ec.key", "ECDHE_ECDSA_WITH_AES_128_GCM_SHA256", client_cert="ec256", ca="clientca.pem"),
] if brssl and os.path.exists(brssl) else []
gos = [
    case("Go TLS 1.3 default", "ec.pem", "ec.key", peer="go"),
    case("Go TLS 1.3 X25519MLKEM768 only", "ec.pem", "ec.key", peer="go", go={"min": "1.3", "curves": "X25519MLKEM768"}),
    case("Go TLS 1.3 only P-256 (HelloRetryRequest)", "ec.pem", "ec.key", peer="go", go={"curves": "P256"}),
    case("Go TLS 1.3 only P-384 (HelloRetryRequest)", "ec.pem", "ec.key", peer="go", go={"curves": "P384"}),
    case("Go TLS 1.3 ChaCha20-Poly1305", "ec.pem", "ec.key", peer="go", offer="4867"),
    case("Go TLS 1.3 AES-256-GCM", "ec.pem", "ec.key", peer="go", offer="4866"),
    case("Go TLS 1.3 RSA certificate (RSA-PSS)", "rsa.pem", "rsa.key", peer="go"),
    case("Go TLS 1.3 Ed25519 certificate", "ed.pem", "ed.key", peer="go"),
    case("Go TLS 1.3 ALPN", "ec.pem", "ec.key", peer="go", alpn="http/1.1", client_alpn="http/1.1"),
    case("Go TLS 1.3 resumption", "ec.pem", "ec.key", peer="go", mode="resume"),
    case("Go TLS 1.2 ticket resumption", "ec.pem", "ec.key", peer="go", go={"max": "1.2"}, mode="resume"),
    case("Go TLS 1.0 ticket resumption", "ec.pem", "ec.key", peer="go", mode="legacy-resume", offer="49161", need="ver=TLS 1.0", go={"min": "1.0", "max": "1.0", "suites": "TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA"}, env_extra={"GODEBUG": "tls10server=1"}),
    case("Go TLS 1.1 ticket resumption", "ec.pem", "ec.key", peer="go", mode="legacy-resume", offer="49161", need="ver=TLS 1.1", go={"min": "1.1", "max": "1.1", "suites": "TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA"}, env_extra={"GODEBUG": "tls10server=1"}),
    case("Go TLS 1.0 client certificate (P-256)", "ec.pem", "ec.key", peer="go", mode="legacy", offer="49161", need="ver=TLS 1.0", client_cert="ec256", ca="clientca.pem", go={"min": "1.0", "max": "1.0", "suites": "TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA"}, env_extra={"GODEBUG": "tls10server=1"}),
    case("Go TLS 1.1 client certificate (RSA)", "ec.pem", "ec.key", peer="go", mode="legacy", offer="49161", need="ver=TLS 1.1", client_cert="rsa", ca="clientca.pem", go={"min": "1.1", "max": "1.1", "suites": "TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA"}, env_extra={"GODEBUG": "tls10server=1"}),
    case("Go TLS 1.3 KeyUpdate", "ec.pem", "ec.key", peer="go", mode="keyupdate"),
    case("Go TLS 1.3 client certificate P-256", "ec.pem", "ec.key", peer="go", client_cert="ec256", ca="clientca.pem"),
    case("Go TLS 1.3 client certificate Ed25519", "ec.pem", "ec.key", peer="go", client_cert="ed", ca="clientca.pem"),
    case("Go TLS 1.2 ECDHE-ECDSA AES-128-GCM", "ec.pem", "ec.key", peer="go", go={"max": "1.2", "suites": "TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256"}),
    case("Go TLS 1.2 ECDHE-ECDSA ChaCha20", "ec.pem", "ec.key", peer="go", go={"max": "1.2", "suites": "TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256"}),
    case("Go TLS 1.2 ECDHE-RSA AES-256-GCM", "rsa.pem", "rsa.key", peer="go", go={"max": "1.2", "suites": "TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384"}),
    case("Go TLS 1.2 ECDHE-RSA ChaCha20", "rsa.pem", "rsa.key", peer="go", go={"max": "1.2", "suites": "TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256"}),
    case("Go TLS 1.2 client certificate", "ec.pem", "ec.key", peer="go", go={"max": "1.2"}, client_cert="ec256", ca="clientca.pem"),
    case("Go TLS 1.2 P-384 key exchange", "ec.pem", "ec.key", peer="go", go={"max": "1.2", "curves": "P384"}),
] if goserver and os.path.exists(goserver) else []
h2s = [case("HTTP/2: Sprint client against Go net/http (GET, 50 KB echo, 300 KB download, concurrent)", "ec.pem", "ec.key", peer="goh2", mode="h2", client_alpn="h2")] if goh2 and os.path.exists(goh2) else []
oss = [
    case("OpenSSL 3.5 TLS 1.3 certificate compression (zlib, RFC 8879)", "ec.pem", "ec.key", peer="ossl", mode="certcomp:zlib", need="cert-alg=1"),
    case("OpenSSL 3.5 TLS 1.3 certificate compression (brotli)", "ec.pem", "ec.key", peer="ossl", mode="certcomp:brotli", need="cert-alg=2"),
    case("OpenSSL 3.5 TLS 1.3 certificate compression (zstd)", "ec.pem", "ec.key", peer="ossl", mode="certcomp:zstd", need="cert-alg=3"),
    case("OpenSSL 3.5 TLS 1.3 certificate compression, RSA chain (brotli)", "rsa.pem", "rsa.key", peer="ossl", mode="certcomp:brotli", need="cert-alg=2"),
    case("OpenSSL 3.5 TLS 1.3 certificate compression, RSA chain (zstd)", "rsa.pem", "rsa.key", peer="ossl", mode="certcomp:zstd", need="cert-alg=3"),
    case("OpenSSL 3.5 TLS 1.3 certificate compression, all three offered", "ec.pem", "ec.key", peer="ossl", mode="certcomp", need="compressed-cert"),
    case("OpenSSL 3.5 TLS 1.3 0-RTT early data accepted", "ec.pem", "ec.key", peer="ossl", mode="early", need="early-accepted", go=["-early_data"]),
] if ossl and os.path.exists(ossl) else []
ECHD = os.path.join(root, "sprintssl", "tests", "data", "ech")
echs = [
    case("Go TLS 1.3 ECH accepted (Sprint client, X25519MLKEM768 share)", "ec.pem", "ec.key", peer="go", mode="ech=" + os.path.join(ECHD, "list.bin"), need="ech-accepted", go={"echconfig": os.path.join(ECHD, "config.bin"), "echkey": os.path.join(ECHD, "sk.bin")}),
    case("Go TLS 1.3 ECH across a HelloRetryRequest (Sprint client)", "ec.pem", "ec.key", peer="go", mode="ech=" + os.path.join(ECHD, "list.bin"), need="ech-accepted", go={"curves": "P256", "echconfig": os.path.join(ECHD, "config.bin"), "echkey": os.path.join(ECHD, "sk.bin")}),
] if goserver and os.path.exists(goserver) else []
LEG = {"TLS10": "TLS 1.0", "TLS11": "TLS 1.1"}
legs = []
for vn, vv in (("TLS10", "TLS 1.0"), ("TLS11", "TLS 1.1")):
    for nm, cert, key, suite, bs, gs, osn in (("ECDHE-ECDSA AES-128-CBC-SHA", "ec.pem", "ec.key", 49161, "ECDHE_ECDSA_WITH_AES_128_CBC_SHA", "TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA", "ECDHE-ECDSA-AES128-SHA"),
                                              ("ECDHE-RSA AES-256-CBC-SHA", "rsa.pem", "rsa.key", 49172, "ECDHE_RSA_WITH_AES_256_CBC_SHA", "TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA", "ECDHE-RSA-AES256-SHA")):
        if brssl and os.path.exists(brssl):
            legs.append(case(f"BearSSL {vv} {nm}", cert, key, bs, vmax=vn, vmin="TLS10", mode="legacy", offer=str(suite), need="ver=" + vv))
        if goserver and os.path.exists(goserver):
            legs.append(case(f"Go {vv} {nm}", cert, key, peer="go", mode="legacy", offer=str(suite), need="ver=" + vv, go={"min": vv[4:], "max": vv[4:], "suites": gs}, env_extra={"GODEBUG": "tls10server=1"}))
        if ossl and os.path.exists(ossl):
            legs.append(case(f"OpenSSL 3.5 {vv} {nm}", cert, key, peer="ossl", mode="legacy", offer=str(suite), need="ver=" + vv, go=["-tls1" if vn == "TLS10" else "-tls1_1", "-cipher", osn + ":@SECLEVEL=0"]))
res = bear + gos + h2s + oss + echs + legs
print("interop_tcp:", "all passed" if all(res) else f"{res.count(False)} failed"); sys.exit(0 if all(res) else 1)
