#!/usr/bin/env python3
"""ECH test keys for the Go interop: data/ech/{config.bin (one ECHConfig), list.bin (ECHConfigList), sk.bin}. Built independently of sslech.sp."""
import os, struct
from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey
from cryptography.hazmat.primitives import serialization as S
d = os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", "ech")
sk = bytes(range(1, 33))
pk = X25519PrivateKey.from_private_bytes(sk).public_key().public_bytes(S.Encoding.Raw, S.PublicFormat.Raw)
suites = struct.pack(">HHHH", 1, 1, 1, 3)
public = b"public.interop.test"
body = bytes([42]) + struct.pack(">HH", 0x20, 32) + pk + struct.pack(">H", len(suites)) + suites + bytes([64, len(public)]) + public + struct.pack(">H", 0)
cfg = struct.pack(">HH", 0xfe0d, len(body)) + body
open(os.path.join(d, "config.bin"), "wb").write(cfg)
open(os.path.join(d, "list.bin"), "wb").write(struct.pack(">H", len(cfg)) + cfg)
open(os.path.join(d, "sk.bin"), "wb").write(sk)
