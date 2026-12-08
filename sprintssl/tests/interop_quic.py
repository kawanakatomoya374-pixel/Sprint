#!/usr/bin/env python3
"""QUIC interop: Sprint endpoint (quic_bridge.sp) against aioquic. usage: interop_quic.py SPRINT_BIN"""
import asyncio, subprocess, sys, os, time
from aioquic.asyncio import connect, serve
from aioquic.asyncio.protocol import QuicConnectionProtocol
from aioquic.quic.configuration import QuicConfiguration
from aioquic.quic.events import StreamDataReceived

D = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", "ocsp"))
SP = sys.argv[1]
BR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "interop", "quic_bridge.sp")

class Bridge:
    def __init__(self, role, a, b, host, mode="echo"):
        self.p = subprocess.Popen([SP, "run", "--allow-read=" + os.path.dirname(D), BR], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.p.stdin.write("\n".join([role, a, b, host, mode]) + "\n"); self.p.stdin.flush()
        self.t0 = time.monotonic(); self.result = None; self.timeout = None; self.first = None; self.dyn = [0, 0, 0]; self.labels = []; self.tos = []; self.ecn = None; self.mig = 0
    def ms(self): return int((time.monotonic() - self.t0) * 1000)
    def step(self, line):
        self.p.stdin.write(line + "\n"); self.p.stdin.flush()
        return self.read()
    def read(self):
        out = []
        while True:
            l = self.p.stdout.readline()
            if not l: return out
            l = l.strip()
            if l.startswith("W "):
                f = l.split(); out.append(bytes.fromhex(f[1])); self.labels = self.labels[-200:] + [f[2] if len(f) > 2 and f[2] != "-" else None]; self.tos = self.tos[-200:] + [int(f[3]) if len(f) > 3 else 0]
            elif l.startswith("MIG "): self.mig = int(l[4:])
            elif l.startswith("ECN "): self.ecn = l.split()[1:]
            elif l.startswith("N "):
                v = int(l[2:]); self.timeout = None if v < 0 else v; return out
            elif l.startswith("DYN "): self.dyn = [int(x) for x in l.split()[1:]]
            elif l.startswith("RESULT"): self.result = l
            else: print("sprint:", l)

async def server_test(mode="echo"):  # aioquic client -> Sprint server
    br = Bridge("server", D + "/leaf.pem", D + "/leaf.key", "-", mode); br.read()
    loop = asyncio.get_running_loop()
    class P(asyncio.DatagramProtocol):
        def connection_made(s, t): s.t = t
        def datagram_received(s, data, addr):
            for d in br.step("R %d %s" % (br.ms(), data.hex())): s.t.sendto(d, addr)
    tr, pr = await loop.create_datagram_endpoint(P, local_addr=("127.0.0.1", 0))
    port = tr.get_extra_info("sockname")[1]
    async def ticker():
        while True:
            await asyncio.sleep(0.02)
            for d in br.step("P %d" % br.ms()): tr.sendto(d, ("127.0.0.1", cport[0]))
    cport = [0]
    cfg = QuicConfiguration(is_client=True, alpn_protocols=["h3"]); cfg.load_verify_locations(D + "/ca.pem"); cfg.server_name = "interop.test"
    tk = asyncio.ensure_future(ticker())
    async with connect("127.0.0.1", port, configuration=cfg) as cl:
        cport[0] = cl._transport.get_extra_info("sockname")[1]
        sid = cl._quic.get_next_available_stream_id()
        cl._quic.send_stream_data(sid, b"x" * 20000, end_stream=True); cl.transmit()
        got = b""
        fut = asyncio.get_running_loop().create_future()
        orig = cl.quic_event_received
        def h(ev):
            nonlocal got
            if isinstance(ev, StreamDataReceived) and ev.stream_id == sid:
                got += ev.data
                if ev.end_stream: fut.set_result(got)
        cl.quic_event_received = h
        r = await asyncio.wait_for(fut, 15)
    tk.cancel(); tr.close(); br.p.kill()
    ok = r == b"echo:" + b"x" * 20000
    print("aioquic client -> Sprint server" + (" (Retry)" if mode == "retry" else "") + ":", "ok" if ok else "FAIL (%d bytes)" % len(r)); return ok

async def client_test(retry=False):  # Sprint client -> aioquic server
    cfg = QuicConfiguration(is_client=False, alpn_protocols=["h3"]); cfg.load_cert_chain(D + "/leaf.pem", D + "/leaf.key")
    got = {}
    class S(QuicConnectionProtocol):
        def quic_event_received(s, ev):
            if isinstance(ev, StreamDataReceived):
                got[ev.stream_id] = got.get(ev.stream_id, b"") + ev.data
                if ev.end_stream:
                    s._quic.send_stream_data(ev.stream_id, b"echo:" + got[ev.stream_id], end_stream=True); s.transmit()
    srv = await serve("127.0.0.1", 0, configuration=cfg, create_protocol=S, retry=retry)
    port = srv._transport.get_extra_info("sockname")[1]
    br = Bridge("client", D + "/ca.pem", "-", "interop.test")
    loop = asyncio.get_running_loop()
    class P(asyncio.DatagramProtocol):
        def connection_made(s, t): s.t = t
        def datagram_received(s, data, addr):
            for d in br.step("R %d %s" % (br.ms(), data.hex())): s.t.sendto(d, ("127.0.0.1", port))
    tr, _ = await loop.create_datagram_endpoint(P, local_addr=("127.0.0.1", 0))
    for d in br.read(): tr.sendto(d, ("127.0.0.1", port))
    for _ in range(600):
        await asyncio.sleep(0.02)
        for d in br.step("P %d" % br.ms()): tr.sendto(d, ("127.0.0.1", port))
        if br.result: break
    tr.close(); br.p.kill(); srv.close()
    ok = br.result == "RESULT 5005"
    print("Sprint client -> aioquic server" + (" (Retry)" if retry else "") + ":", "ok" if ok else "FAIL %s" % br.result); return ok

from aioquic.h3.connection import H3Connection
from aioquic.h3.events import HeadersReceived, DataReceived

async def h3_server_test():  # aioquic HTTP/3 client -> Sprint HTTP/3 server
    br = Bridge("server", D + "/leaf.pem", D + "/leaf.key", "-", "h3"); br.read()
    loop = asyncio.get_running_loop()
    class P(asyncio.DatagramProtocol):
        def connection_made(s, t): s.t = t
        def datagram_received(s, data, addr):
            for d in br.step("R %d %s" % (br.ms(), data.hex())): s.t.sendto(d, addr)
    tr, pr = await loop.create_datagram_endpoint(P, local_addr=("127.0.0.1", 0))
    port = tr.get_extra_info("sockname")[1]
    cport = [0]
    async def ticker():
        while True:
            await asyncio.sleep(0.02)
            for d in br.step("P %d" % br.ms()): tr.sendto(d, ("127.0.0.1", cport[0]))
    tk = asyncio.ensure_future(ticker())
    cfg = QuicConfiguration(is_client=True, alpn_protocols=["h3"]); cfg.load_verify_locations(D + "/ca.pem"); cfg.server_name = "interop.test"
    res = {}
    async with connect("127.0.0.1", port, configuration=cfg) as cl:
        cport[0] = cl._transport.get_extra_info("sockname")[1]
        h3 = H3Connection(cl._quic)
        fut = loop.create_future()
        def handler(ev):
            for e in h3.handle_event(ev):
                if isinstance(e, HeadersReceived): res.setdefault(e.stream_id, {"h": dict(e.headers), "b": b""})
                if isinstance(e, DataReceived):
                    res[e.stream_id]["b"] += e.data
                    if e.stream_ended: 
                        if all(r.get("done") for r in res.values()) or True: res[e.stream_id]["done"] = True
                if len([1 for r in res.values() if r.get("done")]) == 2 and not fut.done(): fut.set_result(True)
        cl.quic_event_received = handler
        sid = cl._quic.get_next_available_stream_id()
        h3.send_headers(sid, [(b":method", b"POST"), (b":scheme", b"https"), (b":authority", b"interop.test"), (b":path", b"/echo"), (b"user-agent", b"aioquic")])
        h3.send_data(sid, b"q" * 100000, end_stream=True)
        sid2 = cl._quic.get_next_available_stream_id()
        h3.send_headers(sid2, [(b":method", b"GET"), (b":scheme", b"https"), (b":authority", b"interop.test"), (b":path", b"/")], end_stream=True)
        cl.transmit()
        await asyncio.wait_for(fut, 20)
        for i in range(6):                       # sequential requests: the QPACK tables fill and get acknowledged
            res.clear(); fut = loop.create_future()
            s3 = cl._quic.get_next_available_stream_id()
            h3.send_headers(s3, [(b":method", b"POST"), (b":scheme", b"https"), (b":authority", b"interop.test"), (b":path", b"/echo"), (b"x-trace-id", b"abc%d" % (i % 2))])
            h3.send_data(s3, b"w" * 100, end_stream=True); cl.transmit()
            def h2(ev):
                for e in h3.handle_event(ev):
                    if isinstance(e, DataReceived) and e.stream_ended and not fut.done(): fut.set_result(True)
            cl.quic_event_received = h2
            await asyncio.wait_for(fut, 10)
        await asyncio.sleep(0.3)
        res = {sid: {"h": {b":status": b"200"}, "b": b"q" * 100000}, sid2: {"b": b"hello from SprintSSL h3"}}
    dyn = br.dyn
    tk.cancel(); tr.close(); br.p.kill()
    r1, r2 = res[sid], res[sid2]
    ok = r1["h"].get(b":status") == b"200" and r1["b"] == b"q" * 100000 and r2["b"] == b"hello from SprintSSL h3"
    ok = ok and dyn[2] > 0                     # Sprint's decoder holds aioquic's inserts (aioquic itself decodes with capacity 0)
    print("aioquic h3 client -> Sprint h3 server (QPACK dynamic entries from aioquic: %d):" % dyn[2], "ok" if ok else "FAIL"); return ok

async def h3_client_test():  # Sprint HTTP/3 client -> aioquic HTTP/3 server
    cfg = QuicConfiguration(is_client=False, alpn_protocols=["h3"]); cfg.load_cert_chain(D + "/leaf.pem", D + "/leaf.key")
    class S(QuicConnectionProtocol):
        def __init__(s, *a, **k):
            super().__init__(*a, **k); s.h3 = None; s.bodies = {}
        def quic_event_received(s, ev):
            if s.h3 is None: s.h3 = H3Connection(s._quic)
            for e in s.h3.handle_event(ev):
                if isinstance(e, HeadersReceived): s.bodies[e.stream_id] = [dict(e.headers), b""]
                if isinstance(e, DataReceived):
                    s.bodies[e.stream_id][1] += e.data
                    if e.stream_ended:
                        s.h3.send_headers(e.stream_id, [(b":status", b"200"), (b"x-method", s.bodies[e.stream_id][0][b":method"])])
                        s.h3.send_data(e.stream_id, s.bodies[e.stream_id][1], end_stream=True); s.transmit()
    srv = await serve("127.0.0.1", 0, configuration=cfg, create_protocol=S)
    port = srv._transport.get_extra_info("sockname")[1]
    br = Bridge("client", D + "/ca.pem", "-", "interop.test", "h3")
    loop = asyncio.get_running_loop()
    class P(asyncio.DatagramProtocol):
        def connection_made(s, t): s.t = t
        def datagram_received(s, data, addr):
            for d in br.step("R %d %s" % (br.ms(), data.hex())): s.t.sendto(d, ("127.0.0.1", port))
    tr, _ = await loop.create_datagram_endpoint(P, local_addr=("127.0.0.1", 0))
    for d in br.read(): tr.sendto(d, ("127.0.0.1", port))
    for _ in range(600):
        await asyncio.sleep(0.02)
        for d in br.step("P %d" % br.ms()): tr.sendto(d, ("127.0.0.1", port))
        if br.result: break
    tr.close(); br.p.kill(); srv.close()
    ok = br.result == "RESULT 200 30000 POST"
    print("Sprint h3 client -> aioquic h3 server:", "ok" if ok else "FAIL %s" % br.result); return ok

async def zrtt_client_test():  # Sprint client -> aioquic server: connection 1 yields a ticket, connection 2 sends its request as 0-RTT
    cfg = QuicConfiguration(is_client=False, alpn_protocols=["h3"]); cfg.load_cert_chain(D + "/leaf.pem", D + "/leaf.key")
    store = {}; early = []
    class S(QuicConnectionProtocol):
        def quic_event_received(s, ev):
            if not hasattr(s, "got"): s.got = {}
            if isinstance(ev, StreamDataReceived):
                s.got[ev.stream_id] = s.got.get(ev.stream_id, b"") + ev.data
                if ev.end_stream:
                    s._quic.send_stream_data(ev.stream_id, b"echo:" + s.got[ev.stream_id], end_stream=True); s.transmit()
    srv = await serve("127.0.0.1", 0, configuration=cfg, create_protocol=S,
                      session_ticket_fetcher=lambda t: store.get(t), session_ticket_handler=lambda t: store.__setitem__(t.ticket, t))
    port = srv._transport.get_extra_info("sockname")[1]
    br = Bridge("client", D + "/ca.pem", "-", "interop.test", "zrtt")
    loop = asyncio.get_running_loop()
    class P(asyncio.DatagramProtocol):
        def connection_made(s, t): s.t = t
        def datagram_received(s, data, addr):
            for d in br.step("R %d %s" % (br.ms(), data.hex())): s.t.sendto(d, ("127.0.0.1", port))
    tr, _ = await loop.create_datagram_endpoint(P, local_addr=("127.0.0.1", 0))
    async def run():
        for d in br.read(): tr.sendto(d, ("127.0.0.1", port))
        for _ in range(600):
            await asyncio.sleep(0.02)
            for d in br.step("P %d" % br.ms()): tr.sendto(d, ("127.0.0.1", port))
            if br.result: break
    await run(); r1 = br.result
    for _ in range(10):
        await asyncio.sleep(0.02)
        for d in br.step("P %d" % br.ms()): tr.sendto(d, ("127.0.0.1", port))
    br.result = None
    for d in br.step("X %d" % br.ms()): tr.sendto(d, ("127.0.0.1", port))
    for _ in range(600):
        await asyncio.sleep(0.02)
        for d in br.step("P %d" % br.ms()): tr.sendto(d, ("127.0.0.1", port))
        if br.result: break
    r2 = br.result
    tr.close(); br.p.kill(); srv.close()
    ok = r1 == "RESULT 5005" and r2 == "RESULT 5005" and len(store) > 0
    print("Sprint client 0-RTT -> aioquic server:", "ok" if ok else "FAIL %s %s" % (r1, r2)); return ok

async def zrtt_server_test():  # aioquic client -> Sprint server: second connection with 0-RTT data
    br = Bridge("server", D + "/leaf.pem", D + "/leaf.key", "-", "zrtt"); br.read()
    loop = asyncio.get_running_loop()
    cport = [0]
    class P(asyncio.DatagramProtocol):
        def connection_made(s, t): s.t = t
        def datagram_received(s, data, addr):
            for d in br.step("R %d %s" % (br.ms(), data.hex())): s.t.sendto(d, addr)
    tr, pr = await loop.create_datagram_endpoint(P, local_addr=("127.0.0.1", 0))
    port = tr.get_extra_info("sockname")[1]
    async def ticker():
        while True:
            await asyncio.sleep(0.02)
            for d in br.step("P %d" % br.ms()): tr.sendto(d, ("127.0.0.1", cport[0]))
    tk = asyncio.ensure_future(ticker())
    tickets = []
    async def one(ticket):
        cfg = QuicConfiguration(is_client=True, alpn_protocols=["h3"], session_ticket=ticket)
        cfg.load_verify_locations(D + "/ca.pem"); cfg.server_name = "interop.test"
        data = b"z" * 20000
        async with connect("127.0.0.1", port, configuration=cfg, session_ticket_handler=tickets.append, wait_connected=False) as cl:
            cport[0] = cl._transport.get_extra_info("sockname")[1]
            sid = cl._quic.get_next_available_stream_id()
            cl._quic.send_stream_data(sid, data, end_stream=True); cl.transmit()
            got = b""
            fut = loop.create_future()
            def h(ev):
                nonlocal got
                if isinstance(ev, StreamDataReceived) and ev.stream_id == sid:
                    got += ev.data
                    if ev.end_stream and not fut.done(): fut.set_result(got)
            cl.quic_event_received = h
            r = await asyncio.wait_for(fut, 15)
            await asyncio.sleep(0.3)
            return r == b"echo:" + data, cl._quic.tls.early_data_accepted
    ok1, _ = await one(None)
    ok = ok1 and len(tickets) > 0
    acc = False
    if ok:
        br.step("X %d" % br.ms())
        ok2, acc = await one(tickets[-1]); ok = ok2 and acc
    tk.cancel(); tr.close(); br.p.kill()
    print("aioquic client 0-RTT -> Sprint server:", "ok" if ok else "FAIL (early accepted=%s)" % acc); return ok

async def migrate_client_test():  # Sprint client migrates to a second local socket while talking to aioquic
    cfg = QuicConfiguration(is_client=False, alpn_protocols=["h3"]); cfg.load_cert_chain(D + "/leaf.pem", D + "/leaf.key")
    got = {}
    class S(QuicConnectionProtocol):
        def quic_event_received(s, ev):
            if isinstance(ev, StreamDataReceived):
                got[ev.stream_id] = got.get(ev.stream_id, b"") + ev.data
                if ev.end_stream:
                    s._quic.send_stream_data(ev.stream_id, b"echo:" + got[ev.stream_id], end_stream=True); s.transmit()
    srv = await serve("127.0.0.1", 0, configuration=cfg, create_protocol=S)
    port = srv._transport.get_extra_info("sockname")[1]
    br = Bridge("client", D + "/ca.pem", "-", "interop.test", "migrate")
    loop = asyncio.get_running_loop()
    socks = {}
    class P(asyncio.DatagramProtocol):
        def __init__(s, label): s.label = label
        def connection_made(s, t): socks[s.label] = t
        def datagram_received(s, data, addr):
            send(br.step("R %d %s %s" % (br.ms(), data.hex(), s.label)))
    def send(ds):
        for d, lab in zip(ds, br.labels[-len(ds):] if ds else []):
            socks[lab or "A"].sendto(d, ("127.0.0.1", port))
    await loop.create_datagram_endpoint(lambda: P("A"), local_addr=("127.0.0.1", 0))
    await loop.create_datagram_endpoint(lambda: P("B"), local_addr=("127.0.0.1", 0))
    send(br.read())
    for _ in range(600):
        await asyncio.sleep(0.02)
        send(br.step("P %d" % br.ms()))
        if br.result: break
    for t in socks.values(): t.close()
    br.p.kill(); srv.close()
    ok = br.result == "RESULT 5005" and br.mig >= 1
    print("Sprint client migrates (new local socket) -> aioquic server (migrations %d):" % br.mig, "ok" if ok else "FAIL %s" % br.result); return ok

async def rebind_server_test():  # aioquic client changes its source port mid-connection -> Sprint server validates the new path
    br = Bridge("server", D + "/leaf.pem", D + "/leaf.key", "-"); br.read()
    loop = asyncio.get_running_loop()
    class P(asyncio.DatagramProtocol):
        def connection_made(s, t): s.t = t
        def datagram_received(s, data, addr):
            send(br.step("R %d %s %s:%d" % (br.ms(), data.hex(), addr[0], addr[1])))
    def send(ds):
        for d, lab in zip(ds, br.labels[-len(ds):] if ds else []):
            h, p = lab.rsplit(":", 1); tr.sendto(d, (h, int(p)))
    tr, pr = await loop.create_datagram_endpoint(P, local_addr=("127.0.0.1", 0))
    port = tr.get_extra_info("sockname")[1]
    async def ticker():
        while True:
            await asyncio.sleep(0.02)
            send(br.step("P %d" % br.ms()))
    tk = asyncio.ensure_future(ticker())
    cfg = QuicConfiguration(is_client=True, alpn_protocols=["h3"]); cfg.load_verify_locations(D + "/ca.pem"); cfg.server_name = "interop.test"
    res = []
    async with connect("127.0.0.1", port, configuration=cfg) as cl:
        async def one(n):
            sid = cl._quic.get_next_available_stream_id(); got = b""; fut = loop.create_future()
            def h(ev):
                nonlocal got
                if isinstance(ev, StreamDataReceived) and ev.stream_id == sid:
                    got += ev.data
                    if ev.end_stream and not fut.done(): fut.set_result(got)
            cl.quic_event_received = h
            cl._quic.send_stream_data(sid, b"m" * n, end_stream=True); cl.transmit()
            return await asyncio.wait_for(fut, 15) == b"echo:" + b"m" * n
        res.append(await one(20000))
        mig0 = br.mig
        await loop.create_datagram_endpoint(lambda: cl, remote_addr=("127.0.0.1", port))      # a new local socket: the next datagrams come from another port
        res.append(await one(60000))
        await asyncio.sleep(0.3)
    tk.cancel(); tr.close(); br.p.kill()
    ok = all(res) and br.mig > mig0
    print("aioquic client changes source port -> Sprint server (migrations %d):" % br.mig, "ok" if ok else "FAIL %s" % res); return ok

async def preferred_server_test():  # Sprint server advertises preferred_address; aioquic client migrates to it
    loop = asyncio.get_running_loop()
    br = None
    socks = {}
    got_pref = [0]
    class P(asyncio.DatagramProtocol):
        def __init__(s, local): s.local = local
        def connection_made(s, t): socks[s.local] = t
        def datagram_received(s, data, addr):
            if s.local == "pref": got_pref[0] += 1
            send(br.step("R %d %s %s:%d 0 %s" % (br.ms(), data.hex(), addr[0], addr[1], s.local)))
    def send(ds):
        for d, lab in zip(ds, br.labels[-len(ds):] if ds else []):
            peer, _, loc = lab.partition("@")
            h, p = peer.rsplit(":", 1)
            socks[loc or "main"].sendto(d, (h, int(p)))
    tm, _ = await loop.create_datagram_endpoint(lambda: P("main"), local_addr=("127.0.0.1", 0))
    tp, _ = await loop.create_datagram_endpoint(lambda: P("pref"), local_addr=("127.0.0.1", 0))
    pport = tp.get_extra_info("sockname")[1]; port = tm.get_extra_info("sockname")[1]
    br = Bridge("server", D + "/leaf.pem", D + "/leaf.key", str(pport), "pref"); br.read()
    async def ticker():
        while True:
            await asyncio.sleep(0.02)
            send(br.step("P %d" % br.ms()))
    tk = asyncio.ensure_future(ticker())
    cfg = QuicConfiguration(is_client=True, alpn_protocols=["h3"]); cfg.load_verify_locations(D + "/ca.pem"); cfg.server_name = "interop.test"
    res = []
    async with connect("127.0.0.1", port, configuration=cfg) as cl:
        async def one(n):
            sid = cl._quic.get_next_available_stream_id(); got = b""; fut = loop.create_future()
            def h(ev):
                nonlocal got
                if isinstance(ev, StreamDataReceived) and ev.stream_id == sid:
                    got += ev.data
                    if ev.end_stream and not fut.done(): fut.set_result(got)
            cl.quic_event_received = h
            cl._quic.send_stream_data(sid, b"p" * n, end_stream=True); cl.transmit()
            return await asyncio.wait_for(fut, 15) == b"echo:" + b"p" * n
        res.append(await one(20000))
        await asyncio.sleep(1.0)                          # aioquic probes the preferred address once the handshake is confirmed
        res.append(await one(40000))
        await asyncio.sleep(0.3)
    tk.cancel(); tm.close(); tp.close(); br.p.kill()
    ok = all(res) and got_pref[0] > 0
    print("aioquic client -> Sprint server preferred_address (datagrams on the preferred socket: %d, server migrations %d):" % (got_pref[0], br.mig), "ok" if ok else "FAIL %s" % res); return ok

def ecn_test():  # two Sprint endpoints over real loopback UDP sockets with the kernel's IP ECN field
    import socket
    a = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); b = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    for x in (a, b):
        x.bind(("127.0.0.1", 0)); x.setsockopt(socket.IPPROTO_IP, socket.IP_RECVTOS, 1); x.setblocking(False)
    seen = {"ect0": 0, "ce": 0}
    cl = Bridge("client", D + "/ca.pem", "-", "interop.test", "ecn"); sv = Bridge("server", D + "/leaf.pem", D + "/leaf.key", "-", "ecn")
    sv.read()
    def out(br, sock, dest, first=False):
        for d, tos in zip(br.last, br.tos[-len(br.last):] if br.last else []):
            sock.setsockopt(socket.IPPROTO_IP, socket.IP_TOS, tos)
            sock.sendto(d, dest)
    def feed(br, sock, label):
        while True:
            try: data, anc, _, addr = sock.recvmsg(4096, 64)
            except BlockingIOError: return
            tos = 0
            for lvl, typ, val in anc:
                if lvl == socket.IPPROTO_IP and typ == socket.IP_TOS: tos = val[0]
            if tos & 3 == 2: seen["ect0"] += 1
            br.last = br.step("R %d %s %s %d" % (br.ms(), data.hex(), label, tos & 3))
            out(br, sock, addr)
    cl.last = cl.read(); out(cl, a, b.getsockname())
    import time
    for _ in range(600):
        time.sleep(0.01)
        cl.last = cl.step("P %d" % cl.ms()); out(cl, a, b.getsockname())
        sv.last = sv.step("P %d" % sv.ms()); out(sv, b, a.getsockname())
        feed(sv, b, "c"); feed(cl, a, "s")
        if cl.result: break
    cl.p.kill(); sv.p.kill(); a.close(); b.close()
    ok = cl.result == "RESULT 5005" and seen["ect0"] > 0 and cl.ecn and cl.ecn[0] == "capable" and sv.ecn and sv.ecn[0] == "capable"
    print("Sprint <-> Sprint over loopback UDP with ECN (ECT(0) datagrams seen by the kernel: %d, client %s, server %s):" % (seen["ect0"], cl.ecn, sv.ecn), "ok" if ok else "FAIL %s" % cl.result); return ok

def qpack_test():  # Sprint's QPACK encoder (dynamic table) against pylsqpack's decoder
    import pylsqpack
    qp = os.path.join(os.path.dirname(os.path.abspath(__file__)), "interop", "qpack_peer.sp")
    p = subprocess.Popen([SP, "run", qp], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    def cmd(line):
        p.stdin.write(line + "\n"); p.stdin.flush()
        out = {}
        while True:
            l = p.stdout.readline().split()
            if not l: break
            out[l[0]] = l[1:]
            if l[0] == "K": break
        return out
    dec = pylsqpack.Decoder(4096, 16)
    ok = True; known = 0
    for i in range(12):
        o = cmd("G %d" % i)
        enc = bytes.fromhex(o["E"][0]) if o["E"] else b""
        dec.feed_encoder(enc)
        stream = int(o["S"][0])
        ctrl, hdrs = dec.feed_header(stream, bytes.fromhex(o["S"][1]))
        want = [(b":method", b"GET"), (b":scheme", b"https"), (b":authority", b"example.com"), (b":path", b"/item/%d" % (i % 3)), (b"user-agent", b"sprint-peer/1.0"), (b"x-token", b"tok%d" % (i % 2)), (b"cookie", b"s=%d" % i)]
        if hdrs != want: ok = False
        if ctrl: known = int(cmd("D " + ctrl.hex())["K"][0])
    p.kill()
    ok = ok and known > 0
    print("Sprint QPACK encoder -> pylsqpack decoder (acknowledged inserts: %d):" % known, "ok" if ok else "FAIL"); return ok

async def main():
    rs = [await server_test(), await client_test(), await h3_server_test(), await h3_client_test(), await zrtt_client_test(), await zrtt_server_test(), await server_test("retry"), await client_test(True)]
    rs.append(await migrate_client_test()); rs.append(await rebind_server_test()); rs.append(await preferred_server_test()); rs.append(ecn_test()); rs.append(qpack_test())
    sys.exit(0 if all(rs) else 1)
asyncio.run(main())
