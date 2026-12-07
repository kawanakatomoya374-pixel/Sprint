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
    def __init__(self, role, a, b, host):
        self.p = subprocess.Popen([SP, "run", "--allow-read=" + os.path.dirname(D), BR], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.p.stdin.write("\n".join([role, a, b, host]) + "\n"); self.p.stdin.flush()
        self.t0 = time.monotonic(); self.result = None; self.timeout = None; self.first = None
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
            if l.startswith("W "): out.append(bytes.fromhex(l[2:]))
            elif l.startswith("N "):
                v = int(l[2:]); self.timeout = None if v < 0 else v; return out
            elif l.startswith("RESULT"): self.result = l
            else: print("sprint:", l)

async def server_test():  # aioquic client -> Sprint server
    br = Bridge("server", D + "/leaf.pem", D + "/leaf.key", "-"); br.read()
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
    print("aioquic client -> Sprint server:", "ok" if ok else "FAIL (%d bytes)" % len(r)); return ok

async def client_test():  # Sprint client -> aioquic server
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
    print("Sprint client -> aioquic server:", "ok" if ok else "FAIL %s" % br.result); return ok

async def main():
    a = await server_test(); b = await client_test()
    sys.exit(0 if a and b else 1)
asyncio.run(main())
