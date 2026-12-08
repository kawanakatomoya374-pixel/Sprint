# SprintSSL

A TLS library for Sprint, self-contained: nothing outside this folder is needed except the Sprint interpreter's source headers (for the C binding) and a C compiler.
The speed-critical primitives are C; everything else is Sprint.

| Part | Where | What |
|---|---|---|
| `c/` | `sslcore` | SHA-256/384/512, HMAC, HKDF, AES-128/256-GCM, ChaCha20-Poly1305, X25519, Ed25519 (sign and verify), RSA public operation, ECDSA sign / verify and ECDH on P-256 / P-384 / P-521, a random generator. Plain C11 (`sslcore.h`), checked against Python's `cryptography` and the RFC vectors. `sslcore_sp.c` binds it to Sprint as the module `sslcore` (byte strings are `typed.u8`). |
| `sp/sslasn1.sp` | DER reader/writer | |
| `sp/sslx509.sp` | X.509 | parsing, PEM, signature verification (RSA PKCS#1 v1.5 and PSS, ECDSA, Ed25519), chain building and validation against trusted roots, dates, host names (SAN, wildcards, IP addresses), CA / path-length checks |
| `sp/ssltls.sp` | TLS 1.3 / 1.2 | record layer, key schedules, client and server for both versions (AES-GCM, ChaCha20-Poly1305; X25519, P-256, P-384; HelloRetryRequest), PSK resumption (1.3) and RFC 5077 tickets (1.2), client certificates, ALPN, SNI, OCSP staple field, exporter, NSS key log, KeyUpdate |
| `sp/sslkey.sp` | private keys | PEM / DER (PKCS#8, PKCS#1, SEC1), signing with RSA-PSS, RSA PKCS#1 v1.5, ECDSA, Ed25519 |
| `sp/sslech.sp` | ECH | HPKE (RFC 9180, DHKEM X25519 / HKDF-SHA256 / AES-128-GCM or ChaCha20-Poly1305) and ECHConfig handling for Encrypted Client Hello; ssltls does the handshake part, as client (`ech_config_list`) and server (`ech_keys`) |
| `sp/sslquic.sp`, `sp/sslqpack.sp`, `sp/sslh3.sp` | HTTP/3 | QUIC v1 (RFC 9000/9001/9002): packet protection, TLS 1.3 over CRYPTO frames, ACK ranges, loss detection, PTO, NewReno, streams, flow control, anti-amplification; QPACK with the dynamic table (RFC 9204: 4096-byte table, 16 blocked streams, Huffman, never-indexed secrets; insert / duplicate / acknowledgment instructions); HTTP/3 client and server (RFC 9114). Event driven: the caller moves datagrams (`receive` / `poll` / `next_timeout`) |
| `sp/sslhpack.sp`, `sp/sslh2.sp` | HTTP/2 | HPACK (RFC 7541) and an HTTP/2 client and server (RFC 9113): streams, flow control, concurrent requests, trailers, abuse limits; see the header of `sslh2.sp` |
| `sp/sprintssl.sp` | front door | `connect(transport, host, roots, now)`, the netstack transport, a small HTTPS client (`http_get`: Content-Length, chunked or until close) |
| `tests/` | | `kat_test.sp` (RFC vectors), `x509_test.sp` (chains over ECDSA / RSA / Ed25519, names, dates), `tls_loopback.sp` (client and server in memory), `gen_pki.py` (makes the certificates in `tests/data`) |

```
import sprintssl
let roots = sprintssl.load_roots(pem_text)
let conn = sprintssl.connect(transport, "example.com", roots, sprintssl.unix_time([2026, 11, 23, 12, 0, 0]))
let r = sprintssl.http_get(conn, "example.com", "/")        # {status, headers, body}
conn.close()
```

HTTP/2: `let conn = sprintssl.connect(t, host, roots, now, ["h2", "http/1.1"])`, then `if conn.negotiated_alpn == "h2"` use `sslh2.Client(conn).request("GET", host, "/")` (several `submit` / `wait` at once are multiplexed); a server runs `sslh2.Server(conn, handler).serve()` with `conn.alpn = ["h2", "http/1.1"]`. Tested against curl (nghttp2) and Go's net/http in both directions. No server push.

HTTP/3: `let q = sslquic.Connection("client", ["h3"], clock)` (set `q.tls.server_name` / `q.tls.roots`, `q.connect()`), `let h = sslh3.H3(q, "client")`, move datagrams with `q.receive(dg, now)` / `q.poll(now)`, call `h.process()`, then `h.request(...)` and `h.response(sid)`; a server sets `q.tls.chain` / `q.tls.server_key` and `sslh3.H3(q, "server", handler)`. Tested in memory with loss and against aioquic in both directions (`tests/interop_quic.py`). 0-RTT (RFC 9001 4.6): the server sets `q.zero_rtt = true`, a shared `q.early_replay` dict and `q.tls.ticket_key`; the client sets `q.session = <ticket from q.tls.tickets>` before `connect()`, may write streams at once, and reads `q.early_accepted()` afterwards (refused data is re-sent in 1-RTT by itself); a server reads `stream.early` to know data is replayable. HTTP/3 uses it too: a client with `q.session` set can call `h.request(...)` straight after `connect()`; the server answers early GET / HEAD / OPTIONS normally and anything else with 425 Too Early (RFC 8470; the client retries after the handshake), and handlers see `req.early`. Tested in memory (replay, loss, refusal) and against aioquic both ways. Retry (RFC 9000 8.1): a server sets `q.retry = true` (plus a shared `q.token_key` when several Connection objects serve one port, and `q.peer_addr` = the client's address bytes to bind the token to it); the first Initial then only gets a Retry packet (integrity tag per RFC 9001 5.8, 30 s tokens) and a valid token lifts the amplification limit; clients follow a Retry automatically and check `retry_source_connection_id`. Verified against aioquic both ways. Connection migration (RFC 9000 9): pass the sender with `q.receive(dg, now, addr)` (any string or number naming the path) and send what `q.poll_to(now)` returns (`[datagram, addr]` pairs; `poll` is the single-path form). A server follows a client whose address changed once PATH_CHALLENGE / PATH_RESPONSE succeed (3x amplification limit until then, back to the old path when validation fails, fresh connection id, congestion state reset); a client calls `q.migrate(addr)` after the server issued spare connection ids (four active ids each way). Tested in memory (NAT rebinding, client migration, spoofed address) and against aioquic both ways. preferred_address (RFC 9000 9.6): a server sets `q.preferred = {ip4: [127, 0, 0, 1], port4: 4434}`; datagrams that arrive on that address go to `q.receive(dg, now, addr, ecn, "pref")` and the reply to the `client@pref` address `poll_to` names is sent from that socket; a client moves there by itself once the handshake is confirmed (`poll_to` then names `ip:port`). Verified against aioquic's client. HTTP/3 server push (RFC 9114 4.6): a client calls `h.enable_push(max_push_id)` and reads `h.push_ids()`, `h.push_promise(id)`, `h.push_response(id)`; a server handler returns `pushes: [{path, request_headers, status, headers, body}]` next to its response (sent only when the client allowed it; CANCEL_PUSH and MAX_PUSH_ID are honoured, a push stream that overtakes its PUSH_PROMISE waits). ECN (RFC 9000 13.4): `q.ecn = true` marks packets ECT(0); `poll_to` returns `[datagram, address, codepoint]` (set the IP ECN field to the codepoint) and `receive` takes the received IP ECN field as its fourth argument; counts go back in ACK_ECN frames, validation switches marking off when the peer's counts do not add up, CE marks are congestion events without loss (`q.stats.ce`). Tested in memory and between two Sprint endpoints over real loopback sockets (IP_TOS / IP_RECVTOS); aioquic does not send ECN and has no server push, so those two have no external peer here.

A transport is any object with `send(bytes)` and `recv(max, ms)` (bytes, `nil` on timeout, empty at the end). Over the SprintOS network stack use `sprintssl.TcpTransport(stack, tcp_connection)`.

## Using it

In the Sprint tree the C files are part of the interpreter build (the `Makefile` globs `sprintssl/c/*.c`) and the `.sp` files are bundled like the standard library, so `import sprintssl` works
in the interpreter and in SprintOS. `make test` runs `sprintssl/tests/*.sp`; `make os-net-test` runs the network tests in QEMU, including TLS against Python's `ssl` (ECDSA chain with an intermediate,
RSA, Ed25519, 200 KB body, a refused untrusted chain) and an HTTPS GET of a GitHub Pages site (through a TCP relay on the host).
Outside the tree: build `c/*.c` with `make` here (needs `-I<Sprint>/src`), register `lib_sslcore_fns` as the module `sslcore`, and put `sp/` on the import path.

## Limits (honest list)

- Constant time: `ecdh` / `ec_pub` / `ecdsa_sign` on P-256/P-384/P-521 (secret scalar) use complete formulas, a fixed 4-bit window and a constant-time table scan; the portable AES is bitsliced (Boyar-Peralta S-box, no tables) and GHASH is mask-based; X25519 / Ed25519 use the TweetNaCl ladder. `tests/ct_test.sh` checks this with valgrind (secrets marked undefined) and against OpenSSL and Project Wycheproof vectors. ECDSA / RSA verification only touch public values and stay variable time (faster). The portable (no AES-NI) AES-GCM path runs at ~35 MB/s because of this; machines with AES-NI use the hardware path.
- TLS 1.2 and 1.3 are both supported as client and server: ECDHE + AEAD only (ECDSA / RSA / Ed25519 certificates; AES-GCM, ChaCha20-Poly1305; extended master secret with a classic fallback on the client; no renegotiation, no RC4 / static RSA / DHE, no SHA-1 certificates; CBC only in the opt-in legacy mode). Groups: X25519, P-256, P-384, P-521 and the post-quantum hybrid X25519MLKEM768 (TLS 1.3; set `conn.pq = true` on a client to offer it first, servers accept it by default; ML-KEM-768 and SHA-3 are in `c/mlkem.c`, checked against Go's `crypto/mlkem`, ~9k keygen / encaps / decaps per second); HelloRetryRequest switches group. Opt-in legacy TLS 1.0/1.1 (below). 0-RTT, certificate compression and ECH are described below. Revocation: set `conn.ocsp = "check"` (validate a stapled OCSP response, reject revoked / expired / badly signed ones) or `"require"` (also reject a missing staple); no CRLs and no OCSP fetching.
- Session resumption: TLS 1.3 PSK (`psk_dhe_ke`) and TLS 1.2 tickets; `conn.tickets` collects them, pass one as `session` to resume (same server name, while fresh). The server issues tickets when `ticket_key` is set. `conn.key_update()` rotates keys. Client certificates in both directions (`client_chain` / `client_key`, server `client_roots`); keys load with `sslkey.load`.
- Server: set `chain`, `server_key` (from `sslkey.load`), optionally `versions`, `alpn`, `ticket_key`, `client_roots`, `ocsp`. Non-ETLS exceptions during a handshake are mapped to ETLS errors; `tests/server_fuzz_test.sp` feeds mutated ClientHellos to it.
- Constant time also covers RSA private operations (CRT, checked against the public key before release) and ECDSA signing; P-256 / P-384 use complete formulas with fixed-base comb tables for the generator.
- Chain checks: dates, signatures, CA / path length, key usage, serverAuth EKU, unknown critical extensions, DNS / IP name constraints, wildcard only for one label below a registrable name. Host names are matched against the SANs only (never the CN).
- The random generator is HMAC-DRBG (SHA-256), reseeded from `getrandom` / RDRAND on every request. It FAILS (`sslcore.random` raises) until 256 bits of real entropy have been seen. Where no source exists (QEMU's default CPU, SprintOS) the embedder must call `sslcore.allow_weak_random()` explicitly; the output then depends on `sslcore.seed()` input and is for tests only.
- The root store is whatever you pass in (`sprintssl.load_roots(pem)`, or `sprintssl.system_roots()` for the OS bundle on Linux); SprintOS does not ship one yet.
- Tests: `make test-sprintssl` (known answers, X.509 policy cases, loopback, mutated-certificate fuzzing, constant-time / Wycheproof, hardware-vs-portable, and interop with python's ssl / OpenSSL including HelloRetryRequest, all three cipher suites and corrupted server flights).

## Speed

Measured on one core of an x86-64 machine with AES-NI, PCLMULQDQ, SHA extensions and AVX2 (`gcc -O2`), next to BearSSL 0.6 built from source on the same machine
(its portable big-endian/ct64/i31 code, which is what it uses without assembly):

| | SprintSSL | BearSSL |
|---|---|---|
| AES-128-GCM seal | ~3200 MB/s (AES-NI + PCLMULQDQ, 4-block aggregated GHASH) | ~190 MB/s (CTR 319 + GHASH 463) |
| ChaCha20-Poly1305 seal | ~1080 MB/s (AVX2 8-way ChaCha20, 44-bit-limb Poly1305) | ~450 MB/s (ChaCha20 600, Poly1305 1977) |
| SHA-256 | ~1900 MB/s (SHA extensions) | 320 MB/s |
| SHA-512 | ~440 MB/s | 512 MB/s |
| P-256 ECDH (point multiplication) | ~5000 /s | ~1850 /s (i15) |
| ECDSA P-256 verify | ~3500 /s | ~620 /s (i15) |
| P-521 ECDH / sign / verify | ~720 / 1750 / 580 /s | |
| RSA-2048 public operation | ~13000 /s | ~4300 /s (i31) |
| RSA-2048 private operation (constant-time CRT) | ~465 /s | |

The hardware paths are chosen at run time (CPUID); on a CPU without the instructions the portable C code is used. `sprintssl/tests/accel_test.sh` compares both on
7000 random inputs. The big-number code multiplies with 64-bit limbs (Montgomery, R = 2^(32 n) as before) and sets up its constants with about eleven multiplications instead of 64 n doublings.

## Newer TLS features

- **Certificate compression (RFC 8879)**: `c.cert_compress = true` on both ends; the client offers brotli, zstd and zlib (own RFC 7932 / RFC 8878 decoders, `c/brotli.c`, `c/zstd.c`, fuzzed under ASan/UBSan; output capped at the announced size); the server sends zlib only. Verified against OpenSSL 3.5 (built with brotli and zstd) both ways.
- **0-RTT (RFC 8446 2.3)**: the server sets `max_early_data` and a shared `early_replay` dict (the anti-replay store: without it early data is refused and skipped); the client sets `session` (a ticket that allows it) and `early_data` before `handshake()` and reads `early_accepted` afterwards (re-send the data when false); the server reads `early_received`. QUIC uses its own path (see HTTP/3 above). Verified against OpenSSL 3.5 both ways.
- **ECH**: client: `c.ech_config_list = <ECHConfigList bytes>` (needs `server_name`; HelloRetryRequest and GREASE are supported); after a refusal `c.ech_retry` holds the server's new configs and the handshake fails with `ECH was rejected`. Server: `s.ech_keys = [{config: <ECHConfig>, sk: <32-byte X25519 key>}]`. `sslech.make_config` / `make_list` build configs. Verified against Go 1.24 crypto/tls both ways with configs made by an independent generator (`tests/gen_ech.py`).
- **MULX / ADX**: P-256 and P-384 field multiplication uses BMI2 + ADX (two carry chains) when the CPU has them (`tools/gen_adx.py` generates `c/bn_adx.inc`); `-DSSL_NO_ADX` turns it off. About 15 to 25 % faster ECDH.
- **TLS 1.0 / 1.1 (opt-in legacy)**: off by default. Client: `c.min_version = 0x0301` and add CBC suites (`0xc009 0xc00a 0xc013 0xc014`, ECDHE + AES-CBC-SHA) to `offer`. Server: list `0x0302` / `0x0301` in `versions` and the CBC suites in `server_suites`. PRF is MD5 xor SHA-1, Finished and EMS use the MD5||SHA-1 hash, RSA signs raw MD5||SHA-1 and ECDSA signs SHA-1, TLS 1.0 chains IVs with the 1/n-1 split against BEAST, the downgrade sentinel is checked. Session tickets (RFC 5077, bound to the protocol version) and client certificates (RSA over MD5||SHA-1, ECDSA over SHA-1; Ed25519 keys cannot be used) work as in TLS 1.2. Limits: bad CBC padding is handled as zero padding so the MAC still runs (a small Lucky13-style timing residue remains), and the byte-wise constant-time AES is slow. Verified against BearSSL, Go and OpenSSL 3.0 / 3.5 as client and server (tickets: Go and OpenSSL; client certificates: Go and OpenSSL).
