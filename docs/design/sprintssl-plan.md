# SprintSSL completion plan (TLS for production use)

Strictly this is TLS, not SSL; the name stays, the code speaks TLS 1.3 (and, after M3, 1.2).

## 1. What the references teach

### BearSSL 0.6 (design for small, safe, stable)
- TLS <= 1.2 only. One engine state machine over a single I/O buffer; **no malloc**, bounded memory, no recursion.
- Handshake written in a small Forth-like DSL (T0) -> flat state machine; easy to audit, small.
- **Constant time by construction**: bitsliced AES (ct/ct64), ctmul GHASH/Poly1305, constant-time bignum (i15/i31/i32), m31 EC for secret scalars. Optional AES-NI/PCLMUL variants chosen at run time.
- Minimal streaming X.509 (no tree), session cache (LRU), explicit "no feature" stance (no renegotiation, no compression, no RC4/SHA-1 kx).
- Lesson: security comes from *removing* features and from secret-independent code, not from speed tricks.

### OpenSSL (design for speed)
- perlasm per-CPU kernels, picked from CPUID: AES-NI CTR stitched with GHASH (aesni-gcm), VAES/VPCLMUL AVX-512 GCM (16+ blocks/iter), multi-buffer AES/SHA, SHA-NI, ChaCha20 AVX2/AVX512, Poly1305 AVX2/IFMA, nistz256 (P-256 with MULX/ADX, precomputed tables, constant time), x25519 asm, rsaz AVX2/AVX512-IFMA Montgomery (RSA sign).
- Lesson: the big wins are (a) stitching cipher+MAC, (b) wide SIMD with VAES, (c) fixed-width field arithmetic with precomputed comb tables for P-256, (d) CRT+windowed RSA private ops.

## 2. Where SprintSSL stands (measured on this 4-core Xeon, AES-NI/VAES/AVX512/SHA-NI/ADX)
| | SprintSSL (README) | OpenSSL 3.0 (same box) |
|---|---|---|
| AES-128-GCM | ~3200 MB/s | multi-GB/s (VAES) |
| P-256 ECDH | ~4700/s | ~19900/s |
| ECDSA P-256 verify | ~1300/s | ~15600/s |
| X25519 | n/a in README | ~34000/s |
| RSA-2048 verify | ~14800/s | ~52000/s |

Already ahead of BearSSL's portable code everywhere except SHA-512. Behind OpenSSL on public-key by 3-12x.

## 3. Gaps (priority = risk to a production user)
**P0 security**
1. Secret-scalar ECDH/ECDSA-keygen on P-256/P-384 is variable time -> replace with fixed-window constant-time (complete formulas, constant-time table select, constant-time inversion).
2. Portable AES (S-box table) and bitwise GHASH not cache-hardened -> add bitsliced/ct64 AES and ctmul GHASH as the non-AES-NI path.
3. RNG: no RDRAND under QEMU default CPU; require OS entropy, fail closed when none (no silent weak seed). HMAC-DRBG (SP800-90A) with reseed counter.
4. Hostile-input review: fuzz X.509/ASN.1/record/handshake parsers (bounds, size caps, DoS limits on chain depth/length).

**P1 interoperability (what real servers need)**
5. HelloRetryRequest + P-256/P-384 key shares (many servers/ middleboxes pick secp256r1).
6. TLS 1.2 client (ECDHE-ECDSA/RSA + AES-GCM/ChaCha20, extended master secret, no renegotiation) - BearSSL's niche; large share of legacy servers.
7. SNI/ALPN correctness, certificate name matching (wildcard, IP SAN), key-usage/EKU, basicConstraints/pathlen, name constraints, SHA-1 rejection, P-521.
8. Root store: bundle loader for PEM CA bundles; system store lookup on Linux.

**P2 features**
9. Session tickets / resumption (PSK), client certificates, key update, close_notify handling, server-side (RSA/ECDSA signing, cert chain) for SprintOS services.
10. OCSP stapling verification (optional).

**P3 speed**
11. P-256: comb-table fixed-base (keygen/sign), wNAF + Shamir for verify, 64-bit fixed-width field (MULX/ADX) -> target >= 15k ECDH/s.
12. VAES+VPCLMUL AES-GCM (4x wider), AVX512 ChaCha; AArch64 AES/PMULL/SHA2 paths (untestable here -> portable-only fallback gated by runtime flag + QEMU-user tests if available).
13. RSA private op (CRT, windowed) for server mode.

## 4. Test strategy (acceptance for every milestone)
- Known-answer: RFC 8448 TLS1.3 traces, RFC 7748/8032, NIST CAVP / Wycheproof (AES-GCM, ChaCha20-Poly1305, ECDH, ECDSA, RSA, HKDF, X25519).
- Differential: `accel_test.sh` style C-vs-asm on random inputs; compare against Python `cryptography`/OpenSSL.
- Interop: loopback against python `ssl` and `openssl s_server`/`s_client` with forced versions/groups/ciphers (needs a hex/pipe bridge because Sprint has no native sockets in tests; `os-net-test` already relays).
- Constant time: ctgrind-style valgrind run (mark secrets undefined) on every secret-dependent routine; no branch/index on secrets.
- Fuzz: libFuzzer/AFL-style harness over x509_parse, asn1, record decrypt, handshake messages; run under ASan/UBSan.
- Stability: soak (1 GB transfers, 10k handshakes), `make test-gc-stress`, memory-bound check.

## 5. Milestones
- **M1 (P0)**: constant-time P-256/P-384 secret ops, ct64 AES + ctmul GHASH fallback, HMAC-DRBG fail-closed RNG, ctgrind + Wycheproof tests.
- **M2 (P1a)**: HelloRetryRequest + P-256/P-384 key shares, name/EKU/pathlen/constraints checks, PEM bundle loader, fuzz harnesses.
- **M3 (P1b)**: TLS 1.2 client with interop matrix vs openssl.
- **M4 (P2)**: resumption/tickets, client certs, server signing, key update.
- **M5 (P3)**: P-256 comb/MULX speedups, VAES GCM, RSA CRT, AArch64.
Each milestone: tests green, README "Limits" updated, perf recorded in the README table.

## 6. Progress
- **M1 done** (constant-time P-256/P-384 ECDH + keygen, bitsliced table-free AES fallback, HMAC-DRBG that fails closed, ctgrind + OpenSSL differential + Wycheproof ECDH/AES-GCM tests in `sprintssl/tests/ct_test.sh`).
  Measured on the 2.3 GHz Xeon: P-256 ECDH 2.0k/s (variable-time version 2.5k/s), P-384 0.87k/s (1.2k/s); portable AES-GCM 36 MB/s (table version 190 MB/s, not hardened). Speed-ups are M5 items (fixed-base comb for keygen, dedicated doubling, 64-bit fixed-width field).
- **M2 mostly done**: HelloRetryRequest + P-256/P-384 key shares (interop-tested against OpenSSL), EKU / key usage / critical extensions / name constraints / TLD wildcard / pathlen tests, PEM bundle tolerance, `system_roots()`, certificate fuzzing (found and fixed: outer and inner signatureAlgorithm were not compared), 340 corrupted-flight interop runs. Remaining from M2: CRL/OCSP stays out of scope; P-521 roots are skipped.
- **M3 done**: TLS 1.2 client (ECDHE-ECDSA/RSA x AES-128/256-GCM, ChaCha20-Poly1305; PRF, EMS required, downgrade sentinel, HelloRequest ignored) - 10 interop cases against OpenSSL pinned to TLS 1.2 plus corrupted-flight fuzzing for both versions (300 runs).
- **M4 mostly done**: TLS 1.3 resumption (PSK + binder, also after HelloRetryRequest), KeyUpdate, client certificates (Ed25519, ECDSA P-256/P-384; TLS 1.3 and 1.2), constant-time deterministic ECDSA signing (RFC 6979 vector, 300 OpenSSL cross-checks, ctgrind), server-side ECDSA keys. All interop-tested with OpenSSL (client certificates actually required by the server). Not done: RSA-PSS private key operations, server-side tickets / client-cert verification, 0-RTT (intentionally absent).
- **M5 mostly done**: 64-bit-limb Montgomery EC layer (3-8x faster; ECDSA verify ~2.7x), fixed-base comb for G, constant-time RSA CRT signing, `sslkey` (PKCS#8/PKCS#1/SEC1, PSS/PKCS#1/ECDSA/Ed25519), full TLS 1.2 + 1.3 server (tickets, HRR, client auth, OCSP staple, exporter, key log), interop with OpenSSL, Go and BearSSL as clients and servers, server ClientHello fuzzing. OCSP staple validation (client, `sslocsp.sp`) and the X25519MLKEM768 hybrid (`c/mlkem.c`, interop with Go both ways) are done. P-521 is done (ECDH, ECDSA, certificates, TLS 1.2 / 1.3; tested against OpenSSL, valgrind constant-time check). Open: mulx/adx field multiplication, AArch64 testing, 0-RTT / cert compression / ECH, legacy suites (CBC, RSA kex, DHE).
- **HTTP/2 done** (`sslhpack.sp`, `sslh2.sp`): HPACK, frames, streams, flow control, concurrency, abuse limits; client and server verified against curl/nghttp2 and Go net/http in both directions plus in-memory tests with hostile frames. Next: HTTP/3 needs QUIC (separate project), TLS 1.0/1.1 would be opt-in legacy only.
- **HTTP/3 step 1 done** (`sslquic.sp`, `ssl_aes_block` / `ssl_chacha_hp` in C): QUIC variable-length integers, Initial secrets, AEAD packet protection, header protection, packet-number decoding, key update derivation; checked with RFC 9001 A.1 keys and 70 independent vectors. Remaining for HTTP/3: TLS 1.3 handshake over CRYPTO frames (ssltls without the record layer), QUIC transport (frames, streams, flow control, ACKs, loss recovery, congestion control, connection IDs, migration limits, Retry / address validation), UDP I/O, QPACK, HTTP/3 framing. No QUIC peer is available in the test environment yet (needs ngtcp2 / quic-go / aioquic).

- **HTTP/3 done** (`sslquic.sp` connection layer, `sslqpack.sp`, `sslh3.sp`): QUIC handshake over CRYPTO frames, ACK/loss/PTO/NewReno, streams and flow control, key update on receive, QPACK (dynamic table added later), HTTP/3 client and server. Verified in memory (loss up to ~20%) and against aioquic (QUIC echo and HTTP/3, both directions). Not done: 0-RTT, Retry, migration, server push.
- **Certificate compression, 0-RTT, ECH, MULX/ADX done**: RFC 8879 (zlib) against OpenSSL 3.5, 0-RTT against OpenSSL 3.5, ECH against Go 1.24 (both ways), BMI2/ADX field multiplication for P-256/P-384 (cpuid dispatch). Not done: brotli/zstd compression, QUIC 0-RTT, ECH with HelloRetryRequest or GREASE, ECH ECHConfig extensions, TLS 1.0/1.1, AArch64 testing.
- **Remaining candidates done**: TLS 1.0/1.1 opt-in legacy (CBC-SHA suites, MD5||SHA-1 PRF, BEAST split; against BearSSL, Go, OpenSSL), brotli and zstd certificate decompression (own decoders, fuzzed; against OpenSSL 3.5), QUIC 0-RTT (RFC 9001 4.6, anti-replay, transport-parameter check, rejection handling; against aioquic both ways), ECH GREASE and HelloRetryRequest, AArch64 testing under qemu (`make test-sprintssl-a64`). QUIC Retry and HTTP/3 0-RTT are done too. Not done at that point: preferred_address, server push (see below).
- **QPACK dynamic table done** (`sslqpack.sp` Encoder/Decoder/Table, wired into `sslh3.sp`): table up to 4096 bytes, blocked streams (limit 16), eviction guarded by reference counts, acknowledgments; verified against pylsqpack's decoder and aioquic's encoder. Also fixed: late duplicate data on finished request streams closed the connection under packet loss.
- **QUIC connection migration done** (`sslquic.sp`): NEW_CONNECTION_ID / RETIRE_CONNECTION_ID, path validation, passive migration on the server (NAT rebinding, spoof-safe revert), active migration on the client; `receive(dg, now, addr)` and `poll_to(now)`. Verified against aioquic both ways.
- **TLS 1.0/1.1 tickets and client certificates done**: the ticket carries the protocol version (a TLS 1.0 ticket does not resume a TLS 1.1 session); CertificateRequest / CertificateVerify without signature schemes; verified against Go and OpenSSL both ways.
- **preferred_address, HTTP/3 server push and ECN done**: preferred_address against aioquic's client; push with PUSH_PROMISE / MAX_PUSH_ID / CANCEL_PUSH in memory (also under loss); ECN with ECT(0) marking, ACK_ECN validation and CE-as-congestion, verified in memory and over real loopback sockets. 
- **brotli/zstd on the sending side done**: own encoders (`c/brotli.c`, `c/zstd.c`; `sslcore.brotli_encode` / `zstd_encode`), the server picks the client's first algorithm that shrinks the chain; OpenSSL 3.5 `s_client` decodes all three from Sprint (EC and RSA chains), and 150 random inputs round-trip through python `brotli`/`zstandard` under ASan.
- **TLS 1.0/1.1 CBC AES-NI done**: `ssl_accel_cbc` (4-block pipelined decryption, ~11 GB/s open, ~1.4 GB/s seal vs. byte-wise before); the byte-wise constant-time code stays the fallback (non-x86, no AES-NI). Checked against python `cryptography` for AES-128/256.
- **Protocol fuzzing**: `tests/fuzz_proto.sp` (TLS handshakes mutated per message in both directions, QUIC datagrams and random frames into `process_payload`, H3 streams, H2 frames, QPACK/HPACK) found unchecked varint reads in the QUIC frame handlers: a truncated frame raised TypeError/IndexError instead of a clean protocol error (the connection was closed anyway, now the error is explicit); fixed. Mutating ciphertext is rejected by the AEAD, so a test-only `fuzz_hook` on `Conn` mutates handshake plaintext. The C decoders (brotli, zstd, zlib) ran 3M mutated inputs under ASan/UBSan with no finding. Not coverage-guided; no libFuzzer.
- **DoS resistance and constant-time measurement**: `tests/dos_test.sp` (run under a 256 MB heap) found and fixed: no cap on an announced handshake message (16 MB buffered per connection; now 128 KB for a server, 1 MB for a client), unbounded empty handshake / change_cipher_spec records, unbounded records without application data inside one `read()` (empty records, KeyUpdate floods: now 64 per call), and quadratic work from tiny out-of-order QUIC CRYPTO / STREAM fragments (30000 one-byte fragments took 10 s; now at most 1024 fragments). H2 PING / SETTINGS / rapid-reset / CONTINUATION floods and an HPACK bomb were already bounded. Constant time: `tests/ct_more.c` extends the ctgrind run to RSA-CRT, ChaCha20-Poly1305, ML-KEM decapsulation, AES-GCM / CBC and the CBC record check; it found secret-dependent branches in the CBC record check (a plaintext copy only on success, branches on the padding verdict), now branch-free with the accept/reject decision declassified. The padding length still decides how many bytes the MAC hashes (Lucky13, deliberate and marked in the code). `tests/dudect.c` (`make test-sprintssl-timing`) is a dudect-style t-test on x25519, ECDH, ECDSA signing, ML-KEM decapsulation, GCM / ChaCha tag checks and the CBC record: all |t| < 10 on a loaded shared VM (the CBC record had |t| = 30 before the fix); ChaCha-Poly1305 hovers around 3-9, which looks like noise but should be re-run on a quiet machine.
- **Coverage-guided fuzzing (libFuzzer)**: `tools/libfuzz/targets.c` + `run.sh` (10 targets on the C code). First sweep found an out-of-bounds pointer step in the zstd FSE table description reader (a truncated description let the section pointer move past its end; fixed). Needs clang + `libclang-rt-18-dev`; the ADX assembly is excluded from the build (`-DSSL_NO_ADX`, clang runs out of registers under sanitizers). The Sprint-level code (handshake parsers, QUIC, H2/H3) is not covered by coverage guidance, only by the mutation fuzzers.
- **Coverage-guided fuzzing of Sprint code (prototype)**: `tools/covfuzz` builds the VM with `-DSP_COVSTEP` (an edge counter per executed instruction in `vm_loop.inc`, location = function size / module / offset, so corpora stay valid) and registers the map with libFuzzer; one VM runs a target script that registers a callback (`fuzz.register`), and every input is an `sp_call`. JIT off, deterministic, 20M-instruction budget per input (a hang aborts). First target `x509.sp`: ~22k execs/s, 60 s grew the corpus from 44 certificates to 209 inputs with 4094 features; the only report was an `EASN1` kind that is a clean rejection. Next: ClientHello, QUIC frames, H2/H3, HPACK/QPACK targets.
- **covfuzz targets widened**: x509, hpack, qpack (static and dynamic), h2 (server over a fake TLS), clienthello (server first flight) and quicframes (process_payload of an established pair). 6 targets x 10 min (about 33M execs in all, 4-22k/s each): one finding, in HTTP/2: a trailer block with an empty header name raised IndexError (`slice(0, 1)` on an empty string) instead of a stream error; fixed with `starts_with`, regression in `h2_test.sp`. Nothing else after 10 min each; the coverage counts were still growing slowly for quicframes and h2.
- **covfuzz, 8 targets x 30 min** (added `h3`: a client-opened stream into an HTTP/3 server over a real QUIC pair, and `tls_client`: one server handshake message replaced through `fuzz_hook`, TLS 1.3 / 1.2): about 76M execs in all, no finding. Final features: x509 4483, hpack 4052, qpack 7600, h2 13210, clienthello 7471, quicframes 21890, h3 28792, tls_client 11319; every curve had flattened (x509, hpack, qpack, clienthello nearly flat; h3 and quicframes still creeping). The slow targets (h3 150/s, tls_client 500/s) are bound by the handshake work in Sprint. Corpora are not committed (`build/covfuzz/corpus`); `seeds.sp` rebuilds the seeds.
- **Speed against BearSSL 0.6** (`tools/bench_tls/`: `sprintssl_bench.sp` and `bearssl_bench.c`, client and server in one process over in-memory buffers, TLS 1.2 ECDHE-ECDSA P-256 AES-128-GCM, same certificate chain, 2.1 GHz Xeon, 4 vCPU shared VM, 2-3 runs each): full handshake (both sides, including chain verification) SprintSSL 2.1-2.8 ms vs BearSSL (default `ec_all_m31`, no asm curve code) 7.4-7.9 ms; TLS 1.3 handshake in SprintSSL 2.8 ms. Bulk AES-GCM record transfer: SprintSSL 250-300 MiB/s vs BearSSL 670-750 MiB/s of payload (four record passes per byte): the record layer and buffer handling above the C primitives is the cost in Sprint. One platform, one suite, no RSA, no ChaCha.
- **Record-layer speed**: the BearSSL comparison showed bulk AES-GCM at 250-300 MiB/s against 700. Measured, the GCM itself is not the cost (raw `ssl_aes_gcm_seal` is 3.9 us per 16 KB record, 4 GB/s, faster than BearSSL's 5.5 us); the cost was (1) glibc trimming the heap top after every GC batch so each 16 KB buffer faulted its pages in again (`typed.u8(16000)` 5-6.8 us; `mallopt(M_TRIM_THRESHOLD 16 MiB, M_TOP_PAD 1 MiB)` in the CLI: 1.1-1.9 us), (2) the AEAD natives built the result in a temporary buffer and copied it into the typed array (now written in place into an uncleared array: `typed_u8_new_nz`), and (3) about ten 16 KB copies per record in `ssltls.sp`. The record is now sealed with its header as a prefix in one allocation, opened where it lies in the input buffer (`gcm_open(key, nonce, aad, buf, off, len)`), the input buffer is not copied when it holds exactly one record, and `read` hands out the whole record without slicing. Result (same benchmark): TLS 1.2 bulk 270-290 -> 410-570 MiB/s, TLS 1.3 about 380-450 MiB/s (it still copies once to append the content type and once to strip it). Handshake unchanged (2.0-2.6 ms). An attempt at 8-block interleaved CTR + Karatsuba GHASH was slower than the existing 4-block code (3.9 -> 8.8 us) and was dropped.
