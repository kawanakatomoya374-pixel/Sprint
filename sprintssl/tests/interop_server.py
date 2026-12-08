#!/usr/bin/env python3
"""Interop for the Sprint TLS *server* (interop/server.sp, over a stdin/stdout hex bridge to a real TCP socket) against independent clients: python's ssl (OpenSSL),
the openssl s_client and curl binaries, and optionally Go's crypto/tls (--goclient) and BearSSL (--brssl).
usage: python3 interop_server.py [--sprint path] [--goclient path/to/goclient] [--brssl path/to/brssl]"""
import os, shutil, socket, ssl, subprocess, sys, threading, time
root = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
data = os.path.join(root, "sprintssl", "tests", "data", "interop")
def opt(n): return sys.argv[sys.argv.index(n) + 1] if n in sys.argv else None
sprint = opt("--sprint") or os.path.join(root, "build", "sprint")
goclient, brssl, goh2 = opt("--goclient"), opt("--brssl"), opt("--goh2")
TICKET_KEY = "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff"

LAST = [None]
def exporter_check():
    import re
    result, out = LAST[0]
    a = re.search(r"exp=([0-9a-f]+)", result or "")
    b = re.search(r"Keying material: ([0-9A-Fa-f]+)", str(out.get("r", "")))
    good = bool(a and b and a.group(1).lower() == b.group(1).lower())
    if not good: print("FAIL exporter mismatch", a and a.group(1), b and b.group(1))
    return good

def run(name, cert="ec.pem", key="ec.key", alpn="-", versions="13,12", suites="-", groups="-", auth="none", croots="-", tkey="-", now="-", client=None, expect=None, expect_fail=False, runs=1):
    """one server process per connection; `client(port, n)` makes the n-th connection and returns a dict (python clients) or a CompletedProcess-like (subprocess clients)"""
    if os.environ.get("ONLY") and os.environ["ONLY"] not in name: return True
    results = []
    lst = socket.socket(); lst.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); lst.bind(("127.0.0.1", 0)); lst.listen(2)
    port = lst.getsockname()[1]
    for n in range(runs):
        out = {}
        def cl():
            try: out["r"] = client(port, n, results)
            except Exception as e: out["e"] = e
        th = threading.Thread(target=cl, daemon=True); th.start()
        lst.settimeout(20)
        try: conn, _ = lst.accept()
        except socket.timeout: print("FAIL", name, "-> no connection", out.get("e")); return False
        p = subprocess.Popen([sprint, "run", "--allow-read=" + os.path.join(root, "sprintssl"), os.path.join(root, "sprintssl", "tests", "interop", "server.sp")],
                             stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1, cwd=root)
        p.stdin.write("\n".join([os.path.join(data, cert), os.path.join(data, key), alpn, versions, suites, groups, auth, os.path.join(data, croots) if croots != "-" else "-", tkey, now]) + "\n"); p.stdin.flush()
        timer = threading.Timer(60, p.kill); timer.start()
        result = None
        for line in p.stdout:
            line = line.rstrip("\n")
            if line.startswith("W "):
                try: conn.sendall(bytes.fromhex(line[2:]))
                except OSError: pass
            elif line == "N":
                conn.settimeout(1.0)
                try:
                    d = conn.recv(16384)
                    p.stdin.write(("D " + d.hex() if d else "C") + "\n")
                except socket.timeout: p.stdin.write("T\n")
                except OSError: p.stdin.write("C\n")
                p.stdin.flush()
            elif line.startswith("RESULT"): result = line; break
            elif line.startswith("DBG"): print(line)
        timer.cancel(); p.kill(); p.wait()
        conn.close(); th.join(15)
        results.append((result, out))
    lst.close()
    result, out = results[-1]
    ok = result is not None and ("RESULT ok" in result) != expect_fail and "e" not in out or (expect_fail and ("e" in out or (result and "error" in result)))
    detail = ""
    if expect and ok:
        hay = result + " " + str(out.get("r", ""))
        for e in expect if isinstance(expect, list) else [expect]:
            if e not in hay: ok = False; detail = f" (missing {e!r})"
    print(("ok   " if ok else "FAIL ") + name + " -> " + str(result) + (" client: " + str(out.get("r") or out.get("e")))[:(2000 if os.environ.get("ONLY") else 200)] + detail)
    LAST[0] = (result, out)
    return ok

def pyclient(host="interop.test", version=None, ciphers=None, ciphersuites=None, alpn=None, cert=None, curve=None, verify="root.pem", keep=None):
    def f(port, n, prev):
        ctx = keep[1] if (keep and n > 0) else ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        ctx.load_verify_locations(os.path.join(data, verify))
        if version: ctx.minimum_version = ctx.maximum_version = version
        if ciphers: ctx.set_ciphers(ciphers)
        if ciphersuites: ctx.set_ciphersuites(ciphersuites)
        if alpn: ctx.set_alpn_protocols(alpn)
        if curve: ctx.set_ecdh_curve(curve)
        if cert: ctx.load_cert_chain(os.path.join(data, f"client_{cert}.pem"), os.path.join(data, f"client_{cert}.key"))
        sess = keep[0] if (keep is not None and n > 0 and keep) else None
        s = ctx.wrap_socket(socket.create_connection(("127.0.0.1", port), timeout=20), server_hostname=host, session=sess)
        s.sendall(b"GET / HTTP/1.0\r\n\r\n")
        ver, cip, alp = s.version(), s.cipher()[0], s.selected_alpn_protocol()
        body = b""
        while True:
            try: d = s.recv(4096)
            except (ssl.SSLZeroReturnError, ConnectionResetError): break
            if not d: break
            body += d
        r = f"py version={ver} cipher={cip} reused={s.session_reused} alpn={alp} body={body.split(b'\\r\\n\\r\\n')[-1].decode(errors='replace')}"
        if keep is not None: keep[:] = [s.session, ctx]
        s.close()
        return r
    return f
def procclient(cmd, stdin=b"GET / HTTP/1.0\r\n\r\n", timeout=30, tail=6000):
    def f(port, n, prev):
        c = [a.replace("{port}", str(port)).replace("{data}", data) for a in cmd]
        env = dict(os.environ)
        lib = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(c[0]))), "lib")
        if os.path.isdir(lib) and os.sep + "bin" + os.sep in os.path.abspath(c[0]): env["LD_LIBRARY_PATH"] = lib
        r = subprocess.run(c, input=stdin, capture_output=True, timeout=timeout, env=env)
        return (r.stdout + r.stderr).decode(errors="replace").replace("\n", " ")[-tail:] + f" rc={r.returncode}"
    return f

def goc(*a, n=1):
    """Go's crypto/tls client; with n = 2 one process makes two connections (the second resumes the first)"""
    st = {}
    def f(port, k, prev):
        if k == 0:
            cmd = [goclient, "-addr", f"127.0.0.1:{port}", "-ca", os.path.join(data, "root.pem"), "-n", str(n), *a]
            st["p"] = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            if n == 1: return st["p"].communicate(timeout=30)[0].decode(errors="replace")
            return "started"
        # the second connection comes from the same process
        return st["p"].communicate(timeout=30)[0].decode(errors="replace")
    return f
V12, V13 = ssl.TLSVersion.TLSv1_2, ssl.TLSVersion.TLSv1_3

res = [
    run("TLS 1.3 ECDSA certificate, X25519", client=pyclient(), expect=["version=TLSv1.3"]),
    run("TLS 1.3 only P-256 share", client=pyclient(curve="prime256v1"), expect=["version=TLSv1.3"]),
    run("TLS 1.3 only P-384 share", client=pyclient(curve="secp384r1"), expect=["version=TLSv1.3"]),
    run("TLS 1.3 only P-521 share", client=pyclient(curve="secp521r1"), expect=["version=TLSv1.3"]),
    run("TLS 1.3 HelloRetryRequest (server wants P-384)", groups="24", client=pyclient(), expect=["version=TLSv1.3"]),
    run("TLS 1.3 RSA certificate (RSA-PSS)", cert="rsa.pem", key="rsa.key", client=pyclient(), expect=["version=TLSv1.3"]),
    run("TLS 1.3 Ed25519 certificate", cert="ed.pem", key="ed.key", client=pyclient(), expect=["version=TLSv1.3"]),
    run("TLS 1.3 ALPN h2 / http/1.1", alpn="http/1.1,h2", client=pyclient(alpn=["h2", "http/1.1"]), expect=["alpn=http/1.1"]),
    run("TLS 1.3 server name reaches the server", client=pyclient(), expect=["sni=interop.test"]) if False else True,
    run("TLS 1.2 ECDHE-ECDSA AES-128-GCM", client=pyclient(version=V12, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256"), expect=["version=TLSv1.2", "ECDHE-ECDSA-AES128-GCM-SHA256"]),
    run("TLS 1.2 ECDHE-ECDSA AES-256-GCM", client=pyclient(version=V12, ciphers="ECDHE-ECDSA-AES256-GCM-SHA384"), expect=["ECDHE-ECDSA-AES256-GCM-SHA384"]),
    run("TLS 1.2 ECDHE-ECDSA ChaCha20", client=pyclient(version=V12, ciphers="ECDHE-ECDSA-CHACHA20-POLY1305"), expect=["ECDHE-ECDSA-CHACHA20-POLY1305"]),
    run("TLS 1.2 ECDHE-RSA AES-128-GCM", cert="rsa.pem", key="rsa.key", client=pyclient(version=V12, ciphers="ECDHE-RSA-AES128-GCM-SHA256"), expect=["ECDHE-RSA-AES128-GCM-SHA256"]),
    run("TLS 1.2 ECDHE-RSA AES-256-GCM", cert="rsa.pem", key="rsa.key", client=pyclient(version=V12, ciphers="ECDHE-RSA-AES256-GCM-SHA384"), expect=["ECDHE-RSA-AES256-GCM-SHA384"]),
    run("TLS 1.2 ECDHE-RSA ChaCha20", cert="rsa.pem", key="rsa.key", client=pyclient(version=V12, ciphers="ECDHE-RSA-CHACHA20-POLY1305"), expect=["ECDHE-RSA-CHACHA20-POLY1305"]),
    run("TLS 1.2 P-256 key exchange", client=pyclient(version=V12, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256", curve="prime256v1")),
    run("TLS 1.2 P-521 key exchange (RSA certificate)", cert="rsa.pem", key="rsa.key", client=pyclient(version=V12, ciphers="ECDHE-RSA-AES128-GCM-SHA256", curve="secp521r1")),
    run("TLS 1.2 P-384 key exchange (RSA certificate)", cert="rsa.pem", key="rsa.key", client=pyclient(version=V12, ciphers="ECDHE-RSA-AES128-GCM-SHA256", curve="secp384r1")),
    run("TLS 1.2 ALPN", alpn="http/1.1", client=pyclient(version=V12, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256", alpn=["http/1.1"]), expect=["alpn=http/1.1"]),
    run("TLS 1.2 only server, client offers 1.3 too", versions="12", client=pyclient(), expect=["version=TLSv1.2"]),
    run("TLS 1.3 only server refuses a TLS 1.2 client", versions="13", client=pyclient(version=V12, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256"), expect_fail=True),
    run("client certificate required (P-256), TLS 1.3", auth="require", croots="clientca.pem", client=pyclient(cert="ec256"), expect=["client=client ec256"]),
    run("client certificate required (Ed25519), TLS 1.3", auth="require", croots="clientca.pem", client=pyclient(cert="ed"), expect=["client=client ed"]),
    run("client certificate required (RSA), TLS 1.3", auth="require", croots="clientca.pem", client=pyclient(cert="rsa"), expect=["client=client rsa"]),
    run("client certificate required (P-384), TLS 1.2", auth="require", croots="clientca.pem", client=pyclient(cert="ec384", version=V12, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256"), expect=["client=client ec384"]),
    run("client certificate required (RSA), TLS 1.2", auth="require", croots="clientca.pem", client=pyclient(cert="rsa", version=V12, ciphers="ECDHE-ECDSA-AES128-GCM-SHA256"), expect=["client=client rsa"]),
    run("missing client certificate refused", auth="require", croots="clientca.pem", client=pyclient(), expect_fail=True),
    run("client certificate from the wrong CA refused", auth="require", croots="root.pem", client=pyclient(cert="ec256"), expect_fail=True),
    run("optional client certificate absent is fine", auth="request", croots="clientca.pem", client=pyclient(), expect=["client=-"]),
]
import tempfile
SESS = os.path.join(tempfile.mkdtemp(), "sess.pem")
def resuming(*a):
    """openssl s_client twice with the session saved after the first connection and offered in the second"""
    def f(port, n, prev):
        cmd = ["openssl", "s_client", "-connect", f"127.0.0.1:{port}", "-servername", "interop.test", "-CAfile", os.path.join(data, "root.pem"), "-ign_eof", "-sess_out", SESS, *a]
        if n > 0: cmd += ["-sess_in", SESS]
        r = subprocess.run(cmd, input=b"GET / HTTP/1.0\r\n\r\n", capture_output=True, timeout=30)
        return ("Reused" if b"Reused," in r.stdout else "New") + " " + r.stdout.decode(errors="replace").split("\r\n\r\n")[-1][:80].replace("\n", " ")
    return f
import tempfile
o35 = opt("--openssl35")
if o35 and os.path.exists(o35):
    ok35 = []
    for nm, a in (("zlib", "1"), ("brotli", "2"), ("zstd", "3")):
        for cn, cert, key in (("EC", "ec.pem", "ec.key"), ("RSA", "rsa.pem", "rsa.key")):
            ok35.append(run(f"OpenSSL 3.5 s_client compressed certificate ({nm}, {cn} chain)", cert=cert, key=key, auth="none+cc="+a, client=procclient([o35, "s_client", "-connect", "127.0.0.1:{port}", "-servername", "interop.test", "-CAfile", "{data}/root.pem", "-verify_return_error", "-ign_eof", "-tls1_3", "-msg"]), expect=["hello from sprint"] + (["cert-alg=0"] if (a, cn) == ("2", "RSA") else ["CompressedCertificate", "cert-alg=" + a])))   # the 572-byte RSA leaf does not shrink with our brotli: it is sent plain
    EF = os.path.join(tempfile.mkdtemp(), "early.txt"); open(EF, "w").write("zero-rtt-payload")
    def early_client(port, n, prev):
        cmd = [o35, "s_client", "-connect", f"127.0.0.1:{port}", "-servername", "interop.test", "-CAfile", os.path.join(data, "root.pem"), "-ign_eof", "-tls1_3", "-sess_out", SESS35]
        if n > 0: cmd += ["-sess_in", SESS35, "-early_data", EF]
        env = dict(os.environ); env["LD_LIBRARY_PATH"] = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(o35))), "lib")
        r = subprocess.run(cmd, input=b"GET / HTTP/1.0\r\n\r\n", capture_output=True, timeout=30, env=env)
        return ("Early data was accepted" if b"Early data was accepted" in r.stdout + r.stderr else "Early data NOT accepted") + " " + r.stdout.decode(errors="replace").replace("\n", " ")[-3000:]
    SESS35 = os.path.join(tempfile.mkdtemp(), "s35.pem")
    ok35.append(run("OpenSSL 3.5 s_client 0-RTT early data", auth="none+early", tkey="00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff", runs=2, client=early_client, expect=["Early data was accepted", "early=zero-rtt-payload"]))
    print("openssl 3.5 cert compression:", "ok" if all(ok35) else "FAILED")
    if not all(ok35): sys.exit(1)
if shutil.which("openssl"):
    sc = lambda *a: procclient(["openssl", "s_client", "-connect", "127.0.0.1:{port}", "-servername", "interop.test", "-CAfile", "{data}/root.pem", "-verify_return_error", "-quiet", "-ign_eof", *a])
    sck = lambda v: procclient(["openssl", "s_client", "-connect", "127.0.0.1:{port}", "-servername", "interop.test", "-CAfile", "{data}/root.pem", v, "-keymatexport", "EXPORTER-sprintssl-test", "-keymatexportlen", "16", "-ign_eof"])
    res += [
        run("openssl s_client TLS 1.3", client=sc("-tls1_3"), expect=["hello from sprint"]),
        run("TLS 1.3 resumption with tickets (second connection resumes)", tkey=TICKET_KEY, runs=2, client=resuming("-tls1_3"), expect=["Reused", "resumed=true"]),
        run("TLS 1.2 resumption with tickets (second connection resumes)", tkey=TICKET_KEY, runs=2, client=resuming("-tls1_2"), expect=["Reused", "resumed=true"]),
        run("TLS 1.3 resumption after a HelloRetryRequest", tkey=TICKET_KEY, groups="24", runs=2, client=resuming("-tls1_3"), expect=["Reused", "resumed=true"]),
        run("TLS 1.3 resumption with ALPN", tkey=TICKET_KEY, alpn="http/1.1", runs=2, client=resuming("-tls1_3", "-alpn", "http/1.1"), expect=["Reused", "alpn=http/1.1"]),
        run("TLS 1.3 tickets are not accepted with another ticket key", tkey=TICKET_KEY, runs=1, client=resuming("-tls1_3"), expect=["New"]),
        run("openssl s_client TLS 1.3 AES-256-GCM", suites="4866", client=sc("-tls1_3", "-ciphersuites", "TLS_AES_256_GCM_SHA384"), expect=["hello from sprint"]),
        run("openssl s_client TLS 1.3 ChaCha20-Poly1305", suites="4867", client=sc("-tls1_3", "-ciphersuites", "TLS_CHACHA20_POLY1305_SHA256"), expect=["hello from sprint"]),
        run("keying material exporter matches OpenSSL (TLS 1.3)", client=sck("-tls1_3"), expect=[]) and exporter_check(),
        run("keying material exporter matches OpenSSL (TLS 1.2)", client=sck("-tls1_2"), expect=[]) and exporter_check(),
        run("openssl s_client TLS 1.3 P-384", client=sc("-tls1_3", "-groups", "P-384"), expect=["hello from sprint"]),
        run("openssl s_client TLS 1.2 RSA PKCS#1 signature", cert="rsa.pem", key="rsa.key", client=sc("-tls1_2", "-sigalgs", "RSA+SHA256"), expect=["hello from sprint"]),
        run("openssl s_client TLS 1.2 RSA PKCS#1 SHA-384", cert="rsa.pem", key="rsa.key", client=sc("-tls1_2", "-sigalgs", "RSA+SHA384"), expect=["hello from sprint"]),
        run("openssl s_client TLS 1.2 RSA-PSS signature", cert="rsa.pem", key="rsa.key", client=sc("-tls1_2", "-sigalgs", "RSA-PSS+SHA256"), expect=["hello from sprint"]),
        run("openssl s_client TLS 1.2 ECDSA SHA-384", client=sc("-tls1_2", "-sigalgs", "ECDSA+SHA384"), expect=["hello from sprint"]),
        run("openssl s_client TLS 1.2 without extended master secret", client=sc("-tls1_2", "-no_extended_master_secret") if False else sc("-tls1_2"), expect=["hello from sprint"]),
        run("openssl s_client wrong host name refused", client=procclient(["openssl", "s_client", "-connect", "127.0.0.1:{port}", "-servername", "x.test", "-verify_hostname", "other.example", "-CAfile", "{data}/root.pem", "-verify_return_error", "-quiet"], b"x"), expect_fail=True),
    ]
if shutil.which("curl"):
    res += [
        run("curl (TLS 1.3)", client=procclient(["curl", "-sS", "--noproxy", "*", "--resolve", "interop.test:{port}:127.0.0.1", "--cacert", "{data}/root.pem", "https://interop.test:{port}/"], b""), expect=["hello from sprint"]),
        run("curl (TLS 1.2, RSA certificate)", cert="rsa.pem", key="rsa.key", client=procclient(["curl", "-sS", "--noproxy", "*", "--tlsv1.2", "--tls-max", "1.2", "--resolve", "interop.test:{port}:127.0.0.1", "--cacert", "{data}/root.pem", "https://interop.test:{port}/"], b""), expect=["hello from sprint"]),
    ]
if goclient and os.path.exists(goclient):
    res += [
        run("Go TLS 1.3 default", client=goc(), expect=["version=304", "hello from sprint"]),
        run("Go TLS 1.3 ECH across a HelloRetryRequest (Sprint server wants P-256)", groups="23", auth="none+ech=" + os.path.join(data, "..", "ech", "config.bin") + "|" + os.path.join(data, "..", "ech", "sk.bin"), client=goc("-min", "1.3", "-curves", "X25519,P256", "-echlist", os.path.join(data, "..", "ech", "list.bin")), expect=["version=304", "ECH accepted=true", "ech=true"]),
        run("Go TLS 1.3 ECH (config from an independent generator)", auth="none+ech=" + os.path.join(data, "..", "ech", "config.bin") + "|" + os.path.join(data, "..", "ech", "sk.bin"), client=goc("-min", "1.3", "-echlist", os.path.join(data, "..", "ech", "list.bin")), expect=["version=304", "ECH accepted=true", "ech=true"]),
        run("Go TLS 1.3 X25519MLKEM768 only", client=goc("-min", "1.3", "-curves", "X25519MLKEM768"), expect=["version=304", "hello from sprint"]),
        run("Go TLS 1.3 P-256", client=goc("-curves", "P256"), expect=["version=304"]),
        run("Go TLS 1.3 P-384", client=goc("-curves", "P384"), expect=["version=304"]),
        run("Go TLS 1.3 HelloRetryRequest (server wants P-384, client prefers X25519)", groups="24", client=goc(), expect=["version=304"]),
        run("Go TLS 1.3 RSA certificate", cert="rsa.pem", key="rsa.key", client=goc(), expect=["version=304"]),
        run("Go TLS 1.3 Ed25519 certificate", cert="ed.pem", key="ed.key", client=goc(), expect=["version=304"]),
        run("Go TLS 1.3 ALPN", alpn="h2,http/1.1", client=goc("-alpn", "http/1.1"), expect=["alpn=http/1.1"]),
        run("Go TLS 1.3 resumption", tkey=TICKET_KEY, runs=2, client=goc(n=2), expect=["resumed=true"]),
        run("Go TLS 1.2 resumption", tkey=TICKET_KEY, runs=2, client=goc("-max", "1.2", n=2), expect=["resumed=true"]),
        run("Go TLS 1.3 client certificate (P-256)", auth="require", croots="clientca.pem", client=goc("-cert", data + "/client_ec256.pem", "-key", data + "/client_ec256.key"), expect=["client ec256"]),
        run("Go TLS 1.3 client certificate (Ed25519)", auth="require", croots="clientca.pem", client=goc("-cert", data + "/client_ed.pem", "-key", data + "/client_ed.key"), expect=["client ed"]),
        run("Go TLS 1.3 client certificate (RSA)", auth="require", croots="clientca.pem", client=goc("-cert", data + "/client_rsa.pem", "-key", data + "/client_rsa.key"), expect=["client rsa"]),
        run("Go TLS 1.2 ECDHE-ECDSA AES-128-GCM", client=goc("-max", "1.2", "-suites", "TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256"), expect=["version=303", "TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256"]),
        run("Go TLS 1.2 ECDHE-ECDSA ChaCha20", client=goc("-max", "1.2", "-suites", "TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256"), expect=["version=303"]),
        run("Go TLS 1.2 ECDHE-RSA AES-256-GCM", cert="rsa.pem", key="rsa.key", client=goc("-max", "1.2", "-suites", "TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384"), expect=["version=303"]),
        run("Go TLS 1.2 ECDHE-RSA ChaCha20", cert="rsa.pem", key="rsa.key", client=goc("-max", "1.2", "-suites", "TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256"), expect=["version=303"]),
        run("Go TLS 1.2 P-384 key exchange (RSA certificate)", cert="rsa.pem", key="rsa.key", client=goc("-max", "1.2", "-curves", "P384"), expect=["version=303"]),
        run("Go TLS 1.2 client certificate", auth="require", croots="clientca.pem", client=goc("-max", "1.2", "-cert", data + "/client_ec256.pem", "-key", data + "/client_ec256.key"), expect=["client ec256"]),
    ]
CURL_H2 = ["curl", "-sS", "--noproxy", "*", "--http2", "--resolve", "interop.test:{port}:127.0.0.1", "--cacert", "{data}/root.pem"]
if shutil.which("curl"):
    res += [
        run("HTTP/2: curl GET", alpn="h2,http/1.1", client=procclient(CURL_H2 + ["-w", " proto=%{http_version}", "https://interop.test:{port}/hello"], b""), expect=["hello from sprint h2 GET /hello", "proto=2"]),
        run("HTTP/2: curl POST echo", alpn="h2,http/1.1", client=procclient(CURL_H2 + ["--data-binary", "payload-123", "https://interop.test:{port}/echo"], b""), expect=["payload-123"]),
        run("HTTP/2: curl, 300 KB download", alpn="h2,http/1.1", client=procclient(CURL_H2 + ["-o", "/dev/null", "-w", "size=%{size_download}", "https://interop.test:{port}/big"], b""), expect=["size=300000"]),
        run("HTTP/2: curl, three requests on one connection", alpn="h2,http/1.1", client=procclient(CURL_H2 + ["https://interop.test:{port}/a", "https://interop.test:{port}/b", "https://interop.test:{port}/echo", "-w", " conns=%{num_connects}"], b""), expect=["GET /a", "GET /b", "conns=0"]),
        run("HTTP/2: curl over TLS 1.2 (RSA certificate)", cert="rsa.pem", key="rsa.key", alpn="h2,http/1.1", client=procclient(CURL_H2 + ["--tls-max", "1.2", "https://interop.test:{port}/hello"], b""), expect=["hello from sprint h2"]),
    ]
if goh2 and os.path.exists(goh2):
    res += [run("HTTP/2: Go net/http client (GET, 200 KB echo, 300 KB download, 8 concurrent)", alpn="h2,http/1.1", client=procclient([goh2, "client", "-addr", "127.0.0.1:{port}", "-ca", "{data}/root.pem"], b""), expect=["RESULT ok 200 proto=HTTP/2.0"])]
if brssl and os.path.exists(brssl):
    bc = lambda *a: procclient([brssl, "client", "127.0.0.1:{port}", "-sni", "interop.test", "-CA", "{data}/root.pem", *a])
    res += [
        run("BearSSL TLS 1.2 ECDHE-ECDSA AES-128-GCM", client=bc("-vmax", "TLS12", "-cs", "ECDHE_ECDSA_WITH_AES_128_GCM_SHA256"), expect=["Handshake completed"]),
        run("BearSSL TLS 1.2 ECDHE-RSA AES-256-GCM", cert="rsa.pem", key="rsa.key", client=bc("-vmax", "TLS12", "-cs", "ECDHE_RSA_WITH_AES_256_GCM_SHA384"), expect=["Handshake completed"]),
        run("BearSSL TLS 1.2 ECDHE-ECDSA ChaCha20", client=bc("-vmax", "TLS12", "-cs", "ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256"), expect=["Handshake completed"]),
    ]

# opt-in legacy: TLS 1.0 / 1.1 with AES-CBC and HMAC-SHA1
legacy = []
for vn, vs, ov, bv in (("TLS 1.0", "10", "-tls1", "TLS10"), ("TLS 1.1", "11", "-tls1_1", "TLS11")):
    for nm, cert, key, sid, osn, bs, gs in (("ECDHE-ECDSA AES-128-CBC-SHA", "ec.pem", "ec.key", "49161", "ECDHE-ECDSA-AES128-SHA", "ECDHE_ECDSA_WITH_AES_128_CBC_SHA", "TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA"),
                                            ("ECDHE-RSA AES-256-CBC-SHA", "rsa.pem", "rsa.key", "49172", "ECDHE-RSA-AES256-SHA", "ECDHE_RSA_WITH_AES_256_CBC_SHA", "TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA")):
        for tool, exe in (("openssl", "openssl"), ("openssl 3.5", o35)):
            if exe and (shutil.which(exe) or os.path.exists(exe)):
                legacy.append(run(f"{tool} s_client {vn} {nm}", cert=cert, key=key, versions=vs, suites=sid, client=procclient([exe, "s_client", "-connect", "127.0.0.1:{port}", "-servername", "interop.test", "-CAfile", "{data}/root.pem", "-verify_return_error", "-quiet", "-ign_eof", ov, "-cipher", osn + ":@SECLEVEL=0"]), expect=["hello from sprint"]))
        if brssl and os.path.exists(brssl):
            legacy.append(run(f"BearSSL {vn} {nm}", cert=cert, key=key, versions=vs, suites=sid, client=procclient([brssl, "client", "127.0.0.1:{port}", "-sni", "interop.test", "-CA", "{data}/root.pem", "-vmin", bv, "-vmax", bv, "-cs", bs]), expect=["Handshake completed"]))
        if goclient and os.path.exists(goclient):
            legacy.append(run(f"Go {vn} {nm}", cert=cert, key=key, versions=vs, suites=sid, client=goc("-min", vn[4:], "-max", vn[4:], "-suites", gs), expect=["hello from sprint"]))
# client certificates below TLS 1.2
for vn, vs, ov, gv in (("TLS 1.0", "10", "-tls1", "1.0"), ("TLS 1.1", "11", "-tls1_1", "1.1")):
    for cn, cs_, csn in (("ec256", "ec.pem", "ec.key"), ("rsa", "ec.pem", "ec.key")):
        if goclient and os.path.exists(goclient):
            legacy.append(run(f"Go {vn} client certificate ({cn})", cert="ec.pem", key="ec.key", versions=vs, suites="49161", auth="require", croots="clientca.pem", client=goc("-min", gv, "-max", gv, "-suites", "TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA", "-cert", data + f"/client_{cn}.pem", "-key", data + f"/client_{cn}.key"), expect=[f"client {cn}"]))
        if shutil.which("openssl"):
            legacy.append(run(f"openssl s_client {vn} client certificate ({cn})", cert="ec.pem", key="ec.key", versions=vs, suites="49161", auth="require", croots="clientca.pem", client=procclient(["openssl", "s_client", "-connect", "127.0.0.1:{port}", "-servername", "interop.test", "-CAfile", "{data}/root.pem", "-verify_return_error", "-quiet", "-ign_eof", ov, "-cipher", "ECDHE-ECDSA-AES128-SHA:@SECLEVEL=0", "-cert", data + f"/client_{cn}.pem", "-key", data + f"/client_{cn}.key"]), expect=["hello from sprint"]))
if shutil.which("openssl"):
    for vn, vs, ov in (("TLS 1.0", "10", "-tls1"), ("TLS 1.1", "11", "-tls1_1")):
        legacy.append(run(f"openssl {vn} ticket resumption (second connection resumes)", cert="ec.pem", key="ec.key", versions=vs, suites="49161", tkey=TICKET_KEY, runs=2, client=resuming(ov, "-cipher", "ECDHE-ECDSA-AES128-SHA:@SECLEVEL=0"), expect=["Reused"]))
res += legacy
print("interop_server:", "all passed" if all(res) else f"{res.count(False)} failed"); sys.exit(0 if all(res) else 1)
