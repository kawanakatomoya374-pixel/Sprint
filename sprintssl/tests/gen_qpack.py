#!/usr/bin/env python3
"""QPACK vectors from pylsqpack (static table only): data/quic/qpack.txt = hex <TAB> name <TAB> value ..."""
import pylsqpack, os
cases = [
 [(":method","GET"),(":scheme","https"),(":authority","example.com"),(":path","/")],
 [(":status","200"),("content-type","text/html; charset=utf-8"),("server","x"),("content-length","1234")],
 [(":method","POST"),(":path","/a/b?c=d"),("x-custom-header","value with spaces"),("accept-encoding","gzip, deflate, br"),("cookie","a=b")],
 [(":status","404"),("cache-control","no-cache"),("x-"+"y"*200,"z"*300)],
 [(":status","103"),("link","</style.css>; rel=preload"),("access-control-allow-origin","*"),("x-frame-options","deny")],
]
enc = pylsqpack.Encoder(); enc.apply_settings(0, 0)
out = []
for i, c in enumerate(cases):
    ctrl, blk = enc.encode(i * 4, [(n.encode(), v.encode()) for n, v in c])
    assert ctrl == b""
    out.append("\t".join([blk.hex()] + [x for p in c for x in p]))
d = os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", "quic")
open(os.path.join(d, "qpack.txt"), "w").write("\n".join(out) + "\n")
