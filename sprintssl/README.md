# SprintSSL

A TLS library for Sprint, self-contained: nothing outside this folder is needed except the Sprint interpreter's source headers (for the C binding) and a C compiler.
The speed-critical primitives are C; everything else is Sprint.

| Part | Where | What |
|---|---|---|
| `c/` | `sslcore` | SHA-256/384/512, HMAC, HKDF, AES-128/256-GCM, ChaCha20-Poly1305, X25519, Ed25519 (sign and verify), RSA public operation, ECDSA verify and ECDH on P-256 / P-384, a random generator. Plain C11 (`sslcore.h`), checked against Python's `cryptography` and the RFC vectors. `sslcore_sp.c` binds it to Sprint as the module `sslcore` (byte strings are `typed.u8`). |
| `sp/sslasn1.sp` | DER reader/writer | |
| `sp/sslx509.sp` | X.509 | parsing, PEM, signature verification (RSA PKCS#1 v1.5 and PSS, ECDSA, Ed25519), chain building and validation against trusted roots, dates, host names (SAN, wildcards, IP addresses), CA / path-length checks |
| `sp/ssltls.sp` | TLS 1.3 | record layer, key schedule, client handshake and a small server (Ed25519 certificates), `TLS_AES_128_GCM_SHA256`, `TLS_AES_256_GCM_SHA384`, `TLS_CHACHA20_POLY1305_SHA256`, X25519, KeyUpdate |
| `sp/sprintssl.sp` | front door | `connect(transport, host, roots, now)`, the netstack transport, a small HTTPS client (`http_get`: Content-Length, chunked or until close) |
| `tests/` | | `kat_test.sp` (RFC vectors), `x509_test.sp` (chains over ECDSA / RSA / Ed25519, names, dates), `tls_loopback.sp` (client and server in memory), `gen_pki.py` (makes the certificates in `tests/data`) |

```
import sprintssl
let roots = sprintssl.load_roots(pem_text)
let conn = sprintssl.connect(transport, "example.com", roots, sprintssl.unix_time([2026, 11, 23, 12, 0, 0]))
let r = sprintssl.http_get(conn, "example.com", "/")        # {status, headers, body}
conn.close()
```

A transport is any object with `send(bytes)` and `recv(max, ms)` (bytes, `nil` on timeout, empty at the end). Over the SprintOS network stack use `sprintssl.TcpTransport(stack, tcp_connection)`.

## Using it

In the Sprint tree the C files are part of the interpreter build (the `Makefile` globs `sprintssl/c/*.c`) and the `.sp` files are bundled like the standard library, so `import sprintssl` works
in the interpreter and in SprintOS. `make test` runs `sprintssl/tests/*.sp`; `make os-net-test` runs the network tests in QEMU, including TLS against Python's `ssl` (ECDSA chain with an intermediate,
RSA, Ed25519, 200 KB body, a refused untrusted chain) and an HTTPS GET of a GitHub Pages site (through a TCP relay on the host).
Outside the tree: build `c/*.c` with `make` here (needs `-I<Sprint>/src`), register `lib_sslcore_fns` as the module `sslcore`, and put `sp/` on the import path.

## Limits (honest list)

- Constant time: `ecdh` / `ec_pub` on P-256/P-384 (secret scalar) use complete formulas, a fixed 4-bit window and a constant-time table scan; the portable AES is bitsliced (Boyar-Peralta S-box, no tables) and GHASH is mask-based; X25519 / Ed25519 use the TweetNaCl ladder. `tests/ct_test.sh` checks this with valgrind (secrets marked undefined) and against OpenSSL and Project Wycheproof vectors. ECDSA / RSA verification only touch public values and stay variable time (faster). The portable (no AES-NI) AES-GCM path runs at ~35 MB/s because of this; machines with AES-NI use the hardware path.
- TLS 1.2 is client-only and limited to ECDHE + AEAD (ECDSA / RSA certificates; AES-GCM, ChaCha20-Poly1305; extended master secret required; no renegotiation, no CBC / RC4 / static RSA key exchange). No session resumption, no 0-RTT, no client certificates (an empty one is sent when asked), no revocation checking (OCSP / CRL), no P-521 or SHA-1 certificates. Key exchange: X25519, P-256 and P-384 (a HelloRetryRequest switches group).
- Session resumption (TLS 1.3 PSK with `psk_dhe_ke`): `conn.tickets` collects NewSessionTickets, pass one as `session` to `connect` / `Conn` to resume; tickets are only used for the same server name and while fresh. `conn.key_update()` rotates keys. Client certificates: set `client_chain` (DER list) and `client_key` (`{kind: "ed25519", seed}` or `{kind: "ecdsa", curve, priv}`) for TLS 1.3 and 1.2. The built-in server (tests, SprintOS) signs with Ed25519 or ECDSA and offers no tickets / client-certificate checks.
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
| P-256 ECDH (point multiplication) | ~4700 /s | ~1850 /s (i15) |
| ECDSA P-256 verify | ~1300 /s | ~620 /s (i15) |
| RSA-2048 public operation | ~14800 /s | ~4300 /s (i31) |

The hardware paths are chosen at run time (CPUID); on a CPU without the instructions the portable C code is used. `sprintssl/tests/accel_test.sh` compares both on
7000 random inputs. The big-number code multiplies with 64-bit limbs (Montgomery, R = 2^(32 n) as before) and sets up its constants with about eleven multiplications instead of 64 n doublings.
