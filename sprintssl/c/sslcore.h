/* sslcore: the C primitives of SprintSSL. Plain C11 with no dependencies beyond <stdint.h> and <string.h>; sslcore_sp.c binds them to Sprint. */
#ifndef SSLCORE_H
#define SSLCORE_H
#include <stddef.h>
#include <stdint.h>

/* ---- hashes (alg: 256, 384 or 512) ---- */
typedef struct {
    uint32_t h[8];
    uint64_t len;
    uint8_t buf[64];
} ssl_sha256_ctx;
typedef struct {
    uint64_t h[8];
    uint64_t len;
    uint8_t buf[128];
    int is384;
} ssl_sha512_ctx;
void ssl_sha256_init(ssl_sha256_ctx *c);
void ssl_sha256_update(ssl_sha256_ctx *c, const uint8_t *p, size_t n);
void ssl_sha256_final(ssl_sha256_ctx *c, uint8_t out[32]);
void ssl_sha512_init(ssl_sha512_ctx *c, int is384);
void ssl_sha512_update(ssl_sha512_ctx *c, const uint8_t *p, size_t n);
void ssl_sha512_final(ssl_sha512_ctx *c, uint8_t *out); /* 64 bytes (48 for SHA-384) */
int ssl_hash_len(int alg);                               /* 0 for an unknown alg */
int ssl_hash(int alg, const uint8_t *p, size_t n, uint8_t *out);
int ssl_hmac(int alg, const uint8_t *key, size_t kl, const uint8_t *msg, size_t ml, uint8_t *out);
/* legacy (TLS 1.0/1.1): alg 1 = SHA-1, alg 5 = MD5 */
/* certificate compression (RFC 8879): Zstandard and Brotli decoders; *out is malloc'ed; return 0 on success, never more than max bytes */
int ssl_zstd_decompress(const uint8_t *in, size_t n, uint8_t **out, size_t *outn, size_t max);
int ssl_zstd_compress(const uint8_t *in, size_t n, uint8_t **out, size_t *outn);   /* *out is malloc'ed */
int ssl_brotli_compress(const uint8_t *in, size_t n, uint8_t **out, size_t *outn);   /* *out is malloc'ed */
int ssl_brotli_decompress(const uint8_t *in, size_t n, uint8_t **out, size_t *outn, size_t max);
int ssl_legacy_hash_len(int alg);
int ssl_legacy_hash(int alg, const uint8_t *p, size_t n, uint8_t *out);
int ssl_legacy_hmac(int alg, const uint8_t *key, size_t kl, const uint8_t *msg, size_t ml, uint8_t *out);
int ssl_cbc_seal(const uint8_t *key, size_t kl, const uint8_t iv[16], const uint8_t *in, size_t n, uint8_t *out);
int ssl_cbc_open(const uint8_t *key, size_t kl, const uint8_t iv[16], const uint8_t *in, size_t n, uint8_t *out);
long ssl_cbc_record_open(const uint8_t *key, size_t kl, const uint8_t *mac_key, const uint8_t iv[16], const uint8_t hdr13[13], int explicit_iv, const uint8_t *ct, size_t n, uint8_t *out);
int ssl_hkdf_extract(int alg, const uint8_t *salt, size_t sl, const uint8_t *ikm, size_t il, uint8_t *out);
int ssl_hkdf_expand(int alg, const uint8_t *prk, size_t pl, const uint8_t *info, size_t nl, uint8_t *out, size_t olen);

/* ---- AEAD: AES-GCM (key 16 or 32 bytes, nonce 12) and ChaCha20-Poly1305. seal writes n + 16 bytes; open returns 0 when the tag is right ---- */
int ssl_aes_gcm_seal(const uint8_t *key, size_t kl, const uint8_t *nonce, const uint8_t *aad, size_t al, const uint8_t *pt, size_t n, uint8_t *out);
int ssl_aes_gcm_open(const uint8_t *key, size_t kl, const uint8_t *nonce, const uint8_t *aad, size_t al, const uint8_t *ct, size_t n, uint8_t *out); /* n includes the tag */
int ssl_accel_cbc(int enc, const uint8_t *key, size_t kl, const uint8_t iv[16], const uint8_t *in, size_t n, uint8_t *out);   /* AES-NI CBC; -1 without it */
int ssl_accel_aesgcm(void);   /* 1 when this CPU has AES-NI and PCLMULQDQ */
int ssl_accel_gcm(int seal, const uint8_t *key, size_t kl, const uint8_t *nonce, const uint8_t *aad, size_t al, const uint8_t *in, size_t n, uint8_t *out);
size_t ssl_chacha_xor4(const uint8_t key[32], uint32_t ctr, const uint8_t nonce[12], const uint8_t *in, size_t n, uint8_t *out); /* whole 256-byte groups; returns the bytes done */
int ssl_accel_sha256(void);   /* 1 when this CPU has the SHA extensions */
void ssl_accel_sha256_blocks(uint32_t st[8], const uint8_t *data, size_t blocks);
int ssl_accel_avx2(void);
size_t ssl_chacha_xor8(const uint8_t key[32], uint32_t ctr, const uint8_t nonce[12], const uint8_t *in, size_t n, uint8_t *out); /* whole 512-byte groups (AVX2) */
int ssl_aes_block(const uint8_t *key, size_t kl, const uint8_t in[16], uint8_t out[16]);   /* one AES block, for QUIC header protection */
void ssl_chacha_hp(const uint8_t key[32], const uint8_t sample[16], uint8_t out[5]);
void ssl_chacha_seal(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t al, const uint8_t *pt, size_t n, uint8_t *out);
int ssl_chacha_open(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t al, const uint8_t *ct, size_t n, uint8_t *out);

/* ---- Curve25519 ---- */
void ssl_sha3_256(uint8_t out[32], const uint8_t *in, size_t n);
void ssl_sha3_512(uint8_t out[64], const uint8_t *in, size_t n);
void ssl_shake128(uint8_t *out, size_t outn, const uint8_t *in, size_t n);
void ssl_shake256(uint8_t *out, size_t outn, const uint8_t *in, size_t n);
/* ML-KEM-768 (FIPS 203): coins = d || z (64 bytes); encapsulation fails (-1) for a key whose coefficients are not reduced */
void ssl_mlkem768_keygen(uint8_t ek[1184], uint8_t dk[2400], const uint8_t coins[64]);
int ssl_mlkem768_encaps(uint8_t ct[1088], uint8_t ss[32], const uint8_t ek[1184], const uint8_t m[32]);
void ssl_mlkem768_decaps(uint8_t ss[32], const uint8_t ct[1088], const uint8_t dk[2400]);
void ssl_x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]);
void ssl_x25519_base(uint8_t out[32], const uint8_t scalar[32]);
void ssl_ed25519_pub(uint8_t pub[32], const uint8_t seed[32]);
void ssl_ed25519_sign(uint8_t sig[64], const uint8_t *msg, size_t n, const uint8_t seed[32]);
int ssl_ed25519_verify(const uint8_t sig[64], const uint8_t *msg, size_t n, const uint8_t pub[32]); /* 0 when valid */

/* ---- big-number public-key operations (verification only) ---- */
int ssl_rsa_private(const uint8_t *n, size_t nl, const uint8_t *e, size_t el, const uint8_t *p, size_t pl, const uint8_t *q, size_t ql, const uint8_t *dp, size_t dpl, const uint8_t *dq, size_t dql, const uint8_t *qinv, size_t qil, const uint8_t *in, size_t il, uint8_t *out);   /* RSA CRT private operation, constant time; verified against the public key before it is released; 0 on success */
int ssl_rsa_public(const uint8_t *n, size_t nl, const uint8_t *e, size_t el, const uint8_t *in, size_t il, uint8_t *out); /* out has nl bytes; 0 on success */
int ssl_ecdsa_verify(int curve, const uint8_t *pub, size_t pl, const uint8_t *hash, size_t hl, const uint8_t *r, size_t rl, const uint8_t *s, size_t sl); /* curve 256 or 384; pub is 04||X||Y; 0 when valid */
int ssl_ecdh(int curve, uint8_t *out, const uint8_t *pub, size_t pl, const uint8_t *priv, size_t vl);   /* out: the X coordinate; 0 on success */
int ssl_ecdsa_sign(int curve_id, uint8_t *r, uint8_t *s, const uint8_t *priv, size_t pl, const uint8_t *hash, size_t hl);   /* RFC 6979, constant time; r and s are curve-size bytes */
int ssl_ec_pub(int curve, uint8_t *out, const uint8_t *priv, size_t vl);                                /* out: 04||X||Y */

/* ---- random numbers ---- */
void ssl_random_credit(const uint8_t *p, size_t n, int bits);   /* seed material the embedder vouches for: `bits` bits of entropy (256 in all make ssl_random work) */
int ssl_random(uint8_t *out, size_t n);          /* 0, or -1 when no entropy source has been seen (see ssl_random_allow_weak) */
void ssl_random_allow_weak(void);
void ssl_random_seed(const uint8_t *p, size_t n);

/* ---- zlib ---- */
int ssl_zlib_inflate(const uint8_t *in, size_t n, uint8_t **out, size_t *outlen, size_t maxout); /* 0 on success; free(*out) */
size_t ssl_zlib_deflate(const uint8_t *in, size_t n, uint8_t *out, size_t cap); /* zlib stream (fixed Huffman); 0 if cap is too small */
#endif
