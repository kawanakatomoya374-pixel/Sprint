/* sslcore_sp.c: the Sprint module `sslcore` over the primitives in this folder. Byte strings are typed.u8 values (an array of ints 0..255 is accepted as
 * input too). Needs the Sprint source tree's headers (-I<Sprint>/src). */
#include <stdlib.h>
#include <string.h>
#include "lib/lib_int.h"
#include "sslcore.h"

typedef struct {
    const unsigned char *p;
    size_t n;
    unsigned char *tmp;      /* owned copy when the argument was an array */
} bytes_arg;

static int get_bytes(VM *vm, SpValue v, const char *what, bytes_arg *b) {
    b->tmp = NULL;
    const unsigned char *d = typed_u8_data(v);
    if (d) {
        b->p = d;
        b->n = (size_t)typed_len(v);
        return 0;
    }
    if (v.type == T_ARRAY) {
        size_t n = (size_t)AS_ARRAY(v)->len;
        unsigned char *t = malloc(n ? n : 1);
        if (!t) return vm_set_error(vm, E_MEMORY, "out of memory");
        for (size_t i = 0; i < n; i++) {
            SpValue e = array_get(AS_ARRAY(v), (int64_t)i);
            if (e.type != T_INT || e.as.i < 0 || e.as.i > 255) {
                free(t);
                return vm_set_error(vm, E_VALUE, "%s: element %zu is not a byte", what, i);
            }
            t[i] = (unsigned char)e.as.i;
        }
        b->tmp = t;
        b->p = t;
        b->n = n;
        return 0;
    }
    return vm_set_error(vm, E_TYPE, "%s must be bytes (typed.u8), not %s", what, type_name(v));
}
static void put_bytes(bytes_arg *b) { free(b->tmp); b->tmp = NULL; }

#define NEED(var, idx, what) bytes_arg var; if (get_bytes(vm, argv[idx], what, &var)) return 1
#define DONE(var) put_bytes(&var)

static int sc_hash(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int64_t alg;
    if (need_int(vm, argv[0], "alg", &alg)) return 1;
    int hl = ssl_hash_len((int)alg);
    if (!hl) return vm_set_error(vm, E_VALUE, "sslcore.hash: alg must be 256, 384, 512 (or 1/5 for SHA-1/MD5)");
    NEED(d, 1, "data");
    uint8_t out[64];
    ssl_hash((int)alg, d.p, d.n, out);
    DONE(d);
    *ret = typed_u8_from(vm, out, (size_t)hl);
    return 0;
}
static int sc_hmac(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int64_t alg;
    if (need_int(vm, argv[0], "alg", &alg)) return 1;
    int hl = ssl_hash_len((int)alg);
    if (!hl) return vm_set_error(vm, E_VALUE, "sslcore.hmac: alg must be 256, 384, 512 (or 1/5 for SHA-1/MD5)");
    NEED(k, 1, "key");
    bytes_arg d;
    if (get_bytes(vm, argv[2], "data", &d)) { DONE(k); return 1; }
    uint8_t out[64];
    ssl_hmac((int)alg, k.p, k.n, d.p, d.n, out);
    DONE(k); DONE(d);
    *ret = typed_u8_from(vm, out, (size_t)hl);
    return 0;
}
static int sc_hkdf_extract(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int64_t alg;
    if (need_int(vm, argv[0], "alg", &alg)) return 1;
    int hl = ssl_hash_len((int)alg);
    if (!hl) return vm_set_error(vm, E_VALUE, "sslcore.hkdf_extract: bad alg");
    NEED(s, 1, "salt");
    bytes_arg k;
    if (get_bytes(vm, argv[2], "ikm", &k)) { DONE(s); return 1; }
    uint8_t out[64];
    ssl_hkdf_extract((int)alg, s.p, s.n, k.p, k.n, out);
    DONE(s); DONE(k);
    *ret = typed_u8_from(vm, out, (size_t)hl);
    return 0;
}
static int sc_hkdf_expand(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int64_t alg, len;
    if (need_int(vm, argv[0], "alg", &alg) || need_int(vm, argv[3], "length", &len)) return 1;
    int hl = ssl_hash_len((int)alg);
    if (!hl || len < 0 || len > 255 * hl) return vm_set_error(vm, E_VALUE, "sslcore.hkdf_expand: bad alg or length");
    NEED(prk, 1, "prk");
    bytes_arg info;
    if (get_bytes(vm, argv[2], "info", &info)) { DONE(prk); return 1; }
    unsigned char *out = malloc((size_t)len + 1);
    if (!out) { DONE(prk); DONE(info); return vm_set_error(vm, E_MEMORY, "out of memory"); }
    int r = ssl_hkdf_expand((int)alg, prk.p, prk.n, info.p, info.n, out, (size_t)len);
    DONE(prk); DONE(info);
    if (r) { free(out); return vm_set_error(vm, E_VALUE, "sslcore.hkdf_expand: info too long"); }
    *ret = typed_u8_from(vm, out, (size_t)len);
    free(out);
    return 0;
}

/* aead(kind, key, nonce, aad, data): kind 0 AES-GCM seal, 1 AES-GCM open, 2 ChaCha20-Poly1305 seal, 3 open; open gives nil when the tag is wrong.
 * The result is written straight into the new typed array (no temporary buffer, no clearing).
 * seal also takes an optional prefix: the result is prefix || ciphertext || tag, so a record can be made in one allocation;
 * seal's sixth argument is a content type byte appended to the data before sealing (TLS 1.3 inner plaintext), done inside the result buffer;
 * open also takes (buf, off, len): the sealed bytes are buf[off, off + len), so a record is opened where it lies in the input buffer;
 * open's seventh argument 1 returns [content type, plaintext] with the zero padding and the type byte removed (type -1: all zero). */
static int aead_common(VM *vm, int argc, SpValue *argv, SpValue *ret, int chacha, int open) {
    NEED(key, 0, "key");
    bytes_arg nonce, aad, data, prefix;
    prefix.tmp = NULL; prefix.p = NULL; prefix.n = 0;
    if (get_bytes(vm, argv[1], "nonce", &nonce)) { DONE(key); return 1; }
    if (get_bytes(vm, argv[2], "aad", &aad)) { DONE(key); DONE(nonce); return 1; }
    if (get_bytes(vm, argv[3], "data", &data)) { DONE(key); DONE(nonce); DONE(aad); return 1; }
    int err = 0;
    const unsigned char *in = data.p;
    size_t inn = data.n;
    int64_t trailer = -1;
    int strip = 0;
    if (!open && argc > 4 && get_bytes(vm, argv[4], "prefix", &prefix)) { DONE(key); DONE(nonce); DONE(aad); DONE(data); return 1; }
    if (!open && argc > 5 && need_int(vm, argv[5], "trailer", &trailer)) { DONE(key); DONE(nonce); DONE(aad); DONE(data); DONE(prefix); return 1; }
    if (trailer > 255) trailer = 255;
    if (open && argc > 6) { int64_t f; if (need_int(vm, argv[6], "strip", &f)) { DONE(key); DONE(nonce); DONE(aad); DONE(data); return 1; } strip = f != 0; }
    if (open && argc > 5) {
        int64_t off, ln;
        if (need_int(vm, argv[4], "off", &off) || need_int(vm, argv[5], "len", &ln)) { DONE(key); DONE(nonce); DONE(aad); DONE(data); return 1; }
        if (off < 0 || ln < 0 || (uint64_t)off > data.n || (uint64_t)ln > data.n - (uint64_t)off) err = vm_set_error(vm, E_INDEX, "aead open: range outside the buffer");
        else { in = data.p + off; inn = (size_t)ln; }
    }
    if (err) goto done;
    if (nonce.n != 12) err = vm_set_error(vm, E_VALUE, "nonce must be 12 bytes");
    else if (chacha && key.n != 32) err = vm_set_error(vm, E_VALUE, "ChaCha20 key must be 32 bytes");
    else if (!chacha && key.n != 16 && key.n != 32) err = vm_set_error(vm, E_VALUE, "AES key must be 16 or 32 bytes");
    else if (open && inn < 16) { *ret = v_nil(); goto done; }
    if (!err) {
        size_t extra = trailer >= 0 ? 1 : 0;
        size_t outn = open ? inn - 16 : prefix.n + inn + extra + 16;
        SpValue res = typed_u8_new_nz(vm, outn);
        unsigned char *out = typed_u8_data(res);
        int r = 0;
        if (!open && prefix.n) memcpy(out, prefix.p, prefix.n);
        unsigned char *body = out + (open ? 0 : prefix.n);
        if (!open && extra) {                      /* data || type, then sealed in place */
            memcpy(body, in, inn);
            body[inn] = (unsigned char)trailer;
            in = body;
            inn += 1;
        }
        if (chacha && !open) ssl_chacha_seal(key.p, nonce.p, aad.p, aad.n, in, inn, body);
        else if (chacha) r = ssl_chacha_open(key.p, nonce.p, aad.p, aad.n, in, inn, body);
        else if (!open) r = ssl_aes_gcm_seal(key.p, key.n, nonce.p, aad.p, aad.n, in, inn, body);
        else r = ssl_aes_gcm_open(key.p, key.n, nonce.p, aad.p, aad.n, in, inn, body);
        if (r) *ret = v_nil();
        else if (open && strip) {
            int64_t i = (int64_t)outn - 1;
            while (i >= 0 && out[i] == 0) i--;
            int64_t type = i >= 0 ? out[i] : -1;
            typed_u8_truncate(res, i >= 0 ? (size_t)i : 0);
            SArray *a = vm_new_array(vm, 2);
            (void)array_push(vm, a, v_int(type));
            (void)array_push(vm, a, res);
            *ret = v_obj(T_ARRAY, a);
        } else *ret = res;
    }
done:
    DONE(key); DONE(nonce); DONE(aad); DONE(data); DONE(prefix);
    return err;
}
static int sc_gcm_seal(VM *vm, int argc, SpValue *argv, SpValue *ret) { return aead_common(vm, argc, argv, ret, 0, 0); }
static int sc_gcm_open(VM *vm, int argc, SpValue *argv, SpValue *ret) { return aead_common(vm, argc, argv, ret, 0, 1); }
static int sc_chacha_seal(VM *vm, int argc, SpValue *argv, SpValue *ret) { return aead_common(vm, argc, argv, ret, 1, 0); }
static int sc_chacha_open(VM *vm, int argc, SpValue *argv, SpValue *ret) { return aead_common(vm, argc, argv, ret, 1, 1); }

static int sc_x25519(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(k, 0, "scalar");
    bytes_arg p;
    if (get_bytes(vm, argv[1], "point", &p)) { DONE(k); return 1; }
    if (k.n != 32 || p.n != 32) { DONE(k); DONE(p); return vm_set_error(vm, E_VALUE, "x25519 takes 32-byte values"); }
    uint8_t out[32];
    ssl_x25519(out, k.p, p.p);
    DONE(k); DONE(p);
    uint8_t z = 0;
    for (int i = 0; i < 32; i++) z |= out[i];
    *ret = z ? typed_u8_from(vm, out, 32) : v_nil();       /* nil: a low-order point gave the all-zero result */
    return 0;
}
static int sc_x25519_base(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(k, 0, "scalar");
    if (k.n != 32) { DONE(k); return vm_set_error(vm, E_VALUE, "x25519 takes a 32-byte scalar"); }
    uint8_t out[32];
    ssl_x25519_base(out, k.p);
    DONE(k);
    *ret = typed_u8_from(vm, out, 32);
    return 0;
}
static int sc_mlkem_keygen(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(coins, 0, "coins");
    if (coins.n != 64) { DONE(coins); return vm_set_error(vm, E_VALUE, "mlkem_keygen takes 64 bytes"); }
    uint8_t out[1184 + 2400];
    ssl_mlkem768_keygen(out, out + 1184, coins.p);
    DONE(coins);
    *ret = typed_u8_from(vm, out, sizeof out);                 /* ek || dk */
    return 0;
}
static int sc_mlkem_encaps(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(ek, 0, "encapsulation key");
    bytes_arg m;
    if (get_bytes(vm, argv[1], "message", &m)) { DONE(ek); return 1; }
    if (ek.n != 1184 || m.n != 32) { DONE(ek); DONE(m); return vm_set_error(vm, E_VALUE, "mlkem_encaps takes a 1184-byte key and 32 bytes"); }
    uint8_t out[1088 + 32];
    int r = ssl_mlkem768_encaps(out, out + 1088, ek.p, m.p);
    DONE(ek); DONE(m);
    *ret = r ? v_nil() : typed_u8_from(vm, out, sizeof out);   /* ciphertext || shared secret */
    return 0;
}
static int sc_mlkem_decaps(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(ct, 0, "ciphertext");
    bytes_arg dk;
    if (get_bytes(vm, argv[1], "decapsulation key", &dk)) { DONE(ct); return 1; }
    if (ct.n != 1088 || dk.n != 2400) { DONE(ct); DONE(dk); return vm_set_error(vm, E_VALUE, "mlkem_decaps takes a 1088-byte ciphertext and a 2400-byte key"); }
    uint8_t out[32];
    ssl_mlkem768_decaps(out, ct.p, dk.p);
    DONE(ct); DONE(dk);
    *ret = typed_u8_from(vm, out, 32);
    return 0;
}
static int sc_aes_block(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(k, 0, "key");
    bytes_arg b;
    if (get_bytes(vm, argv[1], "block", &b)) { DONE(k); return 1; }
    if (b.n != 16 || (k.n != 16 && k.n != 32)) { DONE(k); DONE(b); return vm_set_error(vm, E_VALUE, "aes_block takes a 16/32-byte key and a 16-byte block"); }
    uint8_t out[16];
    int r = ssl_aes_block(k.p, k.n, b.p, out);
    DONE(k); DONE(b);
    *ret = r ? v_nil() : typed_u8_from(vm, out, 16);
    return 0;
}
static int sc_cbc_seal(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(k, 0, "key");
    bytes_arg iv;
    if (get_bytes(vm, argv[1], "iv", &iv)) { DONE(k); return 1; }
    bytes_arg d;
    if (get_bytes(vm, argv[2], "data", &d)) { DONE(k); DONE(iv); return 1; }
    if (iv.n != 16 || d.n % 16 || (k.n != 16 && k.n != 32)) { DONE(k); DONE(iv); DONE(d); return vm_set_error(vm, E_VALUE, "cbc_seal: bad sizes"); }
    uint8_t *out = malloc(d.n ? d.n : 1);
    if (!out) { DONE(k); DONE(iv); DONE(d); return vm_set_error(vm, E_VALUE, "out of memory"); }
    ssl_cbc_seal(k.p, k.n, iv.p, d.p, d.n, out);
    *ret = typed_u8_from(vm, out, d.n);
    free(out); DONE(k); DONE(iv); DONE(d);
    return 0;
}
/* cbc_record_open(key, mac_key, iv, hdr13, explicit_iv, ct): the plaintext, or nil for any failure */
static int sc_cbc_record_open(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(k, 0, "key");
    bytes_arg mk, iv, hd, ct;
    if (get_bytes(vm, argv[1], "mac_key", &mk)) { DONE(k); return 1; }
    if (get_bytes(vm, argv[2], "iv", &iv)) { DONE(k); DONE(mk); return 1; }
    if (get_bytes(vm, argv[3], "hdr", &hd)) { DONE(k); DONE(mk); DONE(iv); return 1; }
    if (get_bytes(vm, argv[5], "ct", &ct)) { DONE(k); DONE(mk); DONE(iv); DONE(hd); return 1; }
    int64_t ex = 0;
    need_int(vm, argv[4], "explicit", &ex);
    long r = -1;
    uint8_t *out = NULL;
    if (mk.n == 20 && iv.n == 16 && hd.n == 13 && (k.n == 16 || k.n == 32) && (out = malloc(ct.n + 1)) != NULL)
        r = ssl_cbc_record_open(k.p, k.n, mk.p, iv.p, hd.p, (int)ex, ct.p, ct.n, out);
    *ret = r < 0 ? v_nil() : typed_u8_from(vm, out, (size_t)r);
    free(out); DONE(k); DONE(mk); DONE(iv); DONE(hd); DONE(ct);
    return 0;
}
static int sc_chacha_hp(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(k, 0, "key");
    bytes_arg b;
    if (get_bytes(vm, argv[1], "sample", &b)) { DONE(k); return 1; }
    if (b.n != 16 || k.n != 32) { DONE(k); DONE(b); return vm_set_error(vm, E_VALUE, "chacha_hp takes a 32-byte key and a 16-byte sample"); }
    uint8_t out[5];
    ssl_chacha_hp(k.p, b.p, out);
    DONE(k); DONE(b);
    *ret = typed_u8_from(vm, out, 5);
    return 0;
}
static int sc_ed_pub(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(k, 0, "seed");
    if (k.n != 32) { DONE(k); return vm_set_error(vm, E_VALUE, "an Ed25519 seed is 32 bytes"); }
    uint8_t out[32];
    ssl_ed25519_pub(out, k.p);
    DONE(k);
    *ret = typed_u8_from(vm, out, 32);
    return 0;
}
static int sc_ed_sign(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(k, 0, "seed");
    bytes_arg m;
    if (get_bytes(vm, argv[1], "message", &m)) { DONE(k); return 1; }
    if (k.n != 32) { DONE(k); DONE(m); return vm_set_error(vm, E_VALUE, "an Ed25519 seed is 32 bytes"); }
    uint8_t out[64];
    ssl_ed25519_sign(out, m.p, m.n, k.p);
    DONE(k); DONE(m);
    *ret = typed_u8_from(vm, out, 64);
    return 0;
}
static int sc_ed_verify(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(sig, 0, "signature");
    bytes_arg m, pub;
    if (get_bytes(vm, argv[1], "message", &m)) { DONE(sig); return 1; }
    if (get_bytes(vm, argv[2], "public key", &pub)) { DONE(sig); DONE(m); return 1; }
    *ret = v_bool(sig.n == 64 && pub.n == 32 && ssl_ed25519_verify(sig.p, m.p, m.n, pub.p) == 0);
    DONE(sig); DONE(m); DONE(pub);
    return 0;
}
static int sc_rsa_private(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    bytes_arg a[8];
    static const char *names[8] = {"modulus", "exponent", "p", "q", "dp", "dq", "qinv", "message"};
    for (int i = 0; i < 8; i++)
        if (get_bytes(vm, argv[i], names[i], &a[i])) { for (int j = 0; j < i; j++) DONE(a[j]); return 1; }
    size_t nl = a[0].n;
    while (nl > 0 && a[0].p[a[0].n - nl] == 0) nl--;
    unsigned char *out = malloc(nl + 1);
    if (!out) { for (int j = 0; j < 8; j++) DONE(a[j]); return vm_set_error(vm, E_MEMORY, "out of memory"); }
    int r = ssl_rsa_private(a[0].p + (a[0].n - nl), nl, a[1].p, a[1].n, a[2].p, a[2].n, a[3].p, a[3].n, a[4].p, a[4].n, a[5].p, a[5].n, a[6].p, a[6].n, a[7].p, a[7].n, out);
    for (int j = 0; j < 8; j++) DONE(a[j]);
    *ret = r ? v_nil() : typed_u8_from(vm, out, nl);
    free(out);
    return 0;
}
static int sc_rsa_public(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(n, 0, "modulus");
    bytes_arg e, s;
    if (get_bytes(vm, argv[1], "exponent", &e)) { DONE(n); return 1; }
    if (get_bytes(vm, argv[2], "signature", &s)) { DONE(n); DONE(e); return 1; }
    size_t nl = n.n;
    while (nl > 0 && n.p[n.n - nl] == 0) nl--;
    const unsigned char *np = n.p + (n.n - nl);
    unsigned char *out = malloc(nl + 1);
    if (!out) { DONE(n); DONE(e); DONE(s); return vm_set_error(vm, E_MEMORY, "out of memory"); }
    int r = nl >= 64 && nl <= 512 ? ssl_rsa_public(np, nl, e.p, e.n, s.p, s.n, out) : -1;
    DONE(n); DONE(e); DONE(s);
    *ret = r ? v_nil() : typed_u8_from(vm, out, nl);
    free(out);
    return 0;
}
static int sc_ecdsa_verify(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int64_t curve;
    if (need_int(vm, argv[0], "curve", &curve)) return 1;
    NEED(pub, 1, "public key");
    bytes_arg h, r, s;
    if (get_bytes(vm, argv[2], "hash", &h)) { DONE(pub); return 1; }
    if (get_bytes(vm, argv[3], "r", &r)) { DONE(pub); DONE(h); return 1; }
    if (get_bytes(vm, argv[4], "s", &s)) { DONE(pub); DONE(h); DONE(r); return 1; }
    *ret = v_bool(ssl_ecdsa_verify((int)curve, pub.p, pub.n, h.p, h.n, r.p, r.n, s.p, s.n) == 0);
    DONE(pub); DONE(h); DONE(r); DONE(s);
    return 0;
}
static int sc_ecdh(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int64_t curve;
    if (need_int(vm, argv[0], "curve", &curve)) return 1;
    NEED(pub, 1, "public key");
    bytes_arg priv;
    if (get_bytes(vm, argv[2], "private key", &priv)) { DONE(pub); return 1; }
    uint8_t out[66];
    int r = ssl_ecdh((int)curve, out, pub.p, pub.n, priv.p, priv.n);
    DONE(pub); DONE(priv);
    *ret = r ? v_nil() : typed_u8_from(vm, out, curve == 256 ? 32 : curve == 384 ? 48 : 66);
    return 0;
}
static int sc_ecdsa_sign(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int64_t curve;
    if (need_int(vm, argv[0], "curve", &curve)) return 1;
    NEED(priv, 1, "private key");
    bytes_arg dg;
    if (get_bytes(vm, argv[2], "digest", &dg)) { DONE(priv); return 1; }
    uint8_t out[132];
    size_t q = curve == 256 ? 32 : curve == 384 ? 48 : 66;
    int r = (curve == 256 || curve == 384 || curve == 521) ? ssl_ecdsa_sign((int)curve, out, out + q, priv.p, priv.n, dg.p, dg.n) : -1;
    DONE(priv); DONE(dg);
    *ret = r ? v_nil() : typed_u8_from(vm, out, 2 * q);
    memset(out, 0, sizeof out);
    return 0;
}
static int sc_ec_pub(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int64_t curve;
    if (need_int(vm, argv[0], "curve", &curve)) return 1;
    NEED(priv, 1, "private key");
    uint8_t out[133];
    int r = ssl_ec_pub((int)curve, out, priv.p, priv.n);
    DONE(priv);
    *ret = r ? v_nil() : typed_u8_from(vm, out, curve == 256 ? 65 : curve == 384 ? 97 : 133);
    return 0;
}
static int sc_random(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int64_t n;
    if (need_int(vm, argv[0], "n", &n)) return 1;
    if (n < 0 || n > (1 << 20)) return vm_set_error(vm, E_VALUE, "sslcore.random: n out of range");
    unsigned char *b = malloc((size_t)n + 1);
    if (!b) return vm_set_error(vm, E_MEMORY, "out of memory");
    if (ssl_random(b, (size_t)n)) { free(b); return vm_set_error(vm, E_VALUE, "sslcore.random: no entropy source (call sslcore.allow_weak_random() only where none exists)"); }
    *ret = typed_u8_from(vm, b, (size_t)n);
    free(b);
    return 0;
}
static int sc_allow_weak(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)vm; (void)argc; (void)argv;
    ssl_random_allow_weak();
    *ret = v_nil();
    return 0;
}
static int sc_add_entropy(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    int64_t bits;
    NEED(d, 0, "add_entropy");
    if (need_int(vm, argv[1], "add_entropy bits", &bits)) { DONE(d); return 1; }
    ssl_random_credit(d.p, d.n, (int)(bits < 0 ? 0 : bits > 1024 ? 1024 : bits));
    DONE(d);
    *ret = v_nil();
    return 0;
}
static int sc_seed(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(d, 0, "seed");
    ssl_random_seed(d.p, d.n);
    DONE(d);
    *ret = v_nil();
    return 0;
}

/* ---- byte string helpers ---- */
static int sc_concat(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (argv[0].type != T_ARRAY) return vm_set_error(vm, E_TYPE, "sslcore.concat takes an array of byte strings");
    const SArray *a = AS_ARRAY(argv[0]);
    size_t total = 0;
    for (int64_t i = 0; i < a->len; i++) {
        SpValue e = array_get(a, i);
        if (!typed_u8_data(e) && e.type != T_ARRAY) return vm_set_error(vm, E_TYPE, "sslcore.concat: element %lld is not bytes", (long long)i);
        total += e.type == T_ARRAY ? (size_t)AS_ARRAY(e)->len : (size_t)typed_len(e);
    }
    unsigned char *out = malloc(total + 1);
    if (!out) return vm_set_error(vm, E_MEMORY, "out of memory");
    size_t off = 0;
    for (int64_t i = 0; i < a->len; i++) {
        bytes_arg b;
        if (get_bytes(vm, array_get(a, i), "element", &b)) { free(out); return 1; }
        memcpy(out + off, b.p, b.n);
        off += b.n;
        DONE(b);
    }
    *ret = typed_u8_from(vm, out, total);
    free(out);
    return 0;
}
static int sc_eq(VM *vm, int argc, SpValue *argv, SpValue *ret) {   /* constant-time comparison */
    (void)argc;
    NEED(a, 0, "a");
    bytes_arg b;
    if (get_bytes(vm, argv[1], "b", &b)) { DONE(a); return 1; }
    unsigned char d = a.n != b.n;
    for (size_t i = 0; i < a.n && i < b.n; i++) d |= (unsigned char)(a.p[i] ^ b.p[i]);
    *ret = v_bool(d == 0);
    DONE(a); DONE(b);
    return 0;
}
static int sc_hex(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(a, 0, "bytes");
    char *s = malloc(a.n * 2 + 1);
    if (!s) { DONE(a); return vm_set_error(vm, E_MEMORY, "out of memory"); }
    for (size_t i = 0; i < a.n; i++) {
        s[2 * i] = "0123456789abcdef"[a.p[i] >> 4];
        s[2 * i + 1] = "0123456789abcdef"[a.p[i] & 15];
    }
    *ret = vstr(vm, s, a.n * 2);
    free(s);
    DONE(a);
    return 0;
}
static int sc_unhex(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    if (need_str(vm, argv[0], "hex")) return 1;
    size_t n = (size_t)AS_STR(argv[0])->len;
    const char *h = AS_STR(argv[0])->dp;
    if (n % 2) return vm_set_error(vm, E_VALUE, "sslcore.unhex: odd length");
    unsigned char *b = malloc(n / 2 + 1);
    if (!b) return vm_set_error(vm, E_MEMORY, "out of memory");
    for (size_t i = 0; i < n; i++) {
        char c = h[i];
        int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (v < 0) { free(b); return vm_set_error(vm, E_VALUE, "sslcore.unhex: bad digit"); }
        if (i % 2 == 0) b[i / 2] = (unsigned char)(v << 4); else b[i / 2] = (unsigned char)(b[i / 2] | v);
    }
    *ret = typed_u8_from(vm, b, n / 2);
    free(b);
    return 0;
}
static int sc_from_str(VM *vm, int argc, SpValue *argv, SpValue *ret) {   /* the UTF-8 bytes of a string */
    (void)argc;
    if (need_str(vm, argv[0], "s")) return 1;
    *ret = typed_u8_from(vm, (const unsigned char *)AS_STR(argv[0])->dp, (size_t)AS_STR(argv[0])->len);
    return 0;
}
static int sc_to_str(VM *vm, int argc, SpValue *argv, SpValue *ret) {     /* bytes -> string; bytes that are not UTF-8 are replaced by '?' */
    (void)argc;
    NEED(a, 0, "bytes");
    char *s = malloc(a.n + 1);
    if (!s) { DONE(a); return vm_set_error(vm, E_MEMORY, "out of memory"); }
    for (size_t i = 0; i < a.n; i++) s[i] = a.p[i] >= 0x80 ? '?' : (char)a.p[i];
    *ret = vstr(vm, s, a.n);
    free(s);
    DONE(a);
    return 0;
}

static int sc_inflate(VM *vm, int argc, SpValue *argv, SpValue *ret) {   /* zlib stream -> bytes; nil when the data is broken */
    NEED(d, 0, "data");
    int64_t max = 1 << 30;
    if (argc > 1 && need_int(vm, argv[1], "max", &max)) { DONE(d); return 1; }
    uint8_t *out = NULL;
    size_t n = 0;
    int r = ssl_zlib_inflate(d.p, d.n, &out, &n, (size_t)max);
    DONE(d);
    if (r) { *ret = v_nil(); return 0; }
    *ret = typed_u8_from(vm, out, n);
    free(out);
    return 0;
}

static int sc_deflate(VM *vm, int argc, SpValue *argv, SpValue *ret) {   /* bytes -> zlib stream */
    (void)argc;
    NEED(d, 0, "data");
    size_t cap = d.n + d.n / 2 + 64;
    uint8_t *out = malloc(cap);
    if (!out) { DONE(d); return vm_set_error(vm, E_MEMORY, "out of memory"); }
    size_t n = ssl_zlib_deflate(d.p, d.n, out, cap);
    DONE(d);
    if (n == 0) { free(out); return vm_set_error(vm, E_VALUE, "deflate failed"); }
    *ret = typed_u8_from(vm, out, n);
    free(out);
    return 0;
}

static int sc_zstd_encode(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(d, 0, "data");
    uint8_t *out = NULL;
    size_t n = 0;
    int r = ssl_zstd_compress(d.p, d.n, &out, &n);
    DONE(d);
    if (r) return vm_set_error(vm, E_VALUE, "zstd compression failed");
    *ret = typed_u8_from(vm, out, n);
    free(out);
    return 0;
}

static int sc_brotli_encode(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(d, 0, "data");
    uint8_t *out = NULL;
    size_t n = 0;
    int r = ssl_brotli_compress(d.p, d.n, &out, &n);
    DONE(d);
    if (r) return vm_set_error(vm, E_VALUE, "brotli compression failed");
    *ret = typed_u8_from(vm, out, n);
    free(out);
    return 0;
}

static int sc_decomp(VM *vm, int argc, SpValue *argv, SpValue *ret, int brotli) {
    NEED(d, 0, "data");
    int64_t max = 1 << 24;
    if (argc > 1 && need_int(vm, argv[1], "max", &max)) { DONE(d); return 1; }
    uint8_t *out = NULL;
    size_t n = 0;
    int r = brotli ? ssl_brotli_decompress(d.p, d.n, &out, &n, (size_t)max) : ssl_zstd_decompress(d.p, d.n, &out, &n, (size_t)max);
    DONE(d);
    if (r) { *ret = v_nil(); return 0; }
    *ret = typed_u8_from(vm, out, n);
    free(out);
    return 0;
}
static int sc_zstd(VM *vm, int argc, SpValue *argv, SpValue *ret) { return sc_decomp(vm, argc, argv, ret, 0); }
static int sc_brotli(VM *vm, int argc, SpValue *argv, SpValue *ret) { return sc_decomp(vm, argc, argv, ret, 1); }

/* bytes -> string, keeping valid UTF-8 and replacing every byte that is not part of a valid sequence by '?' */
static int sc_to_text(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    NEED(a, 0, "bytes");
    char *s = malloc(a.n + 1);
    if (!s) { DONE(a); return vm_set_error(vm, E_MEMORY, "out of memory"); }
    size_t i = 0;
    while (i < a.n) {
        unsigned char c = a.p[i];
        size_t k = c < 0x80 ? 1 : (c >= 0xC2 && c <= 0xDF) ? 2 : (c >= 0xE0 && c <= 0xEF) ? 3 : (c >= 0xF0 && c <= 0xF4) ? 4 : 0;
        int ok = k > 0 && i + k <= a.n;
        for (size_t j = 1; ok && j < k; j++) ok = (a.p[i + j] & 0xC0) == 0x80;
        if (ok && k == 3) {
            unsigned v = ((unsigned)(c & 15) << 12) | ((unsigned)(a.p[i + 1] & 63) << 6) | (a.p[i + 2] & 63u);
            ok = v >= 0x800 && (v < 0xD800 || v > 0xDFFF);
        } else if (ok && k == 4) {
            unsigned v = ((unsigned)(c & 7) << 18) | ((unsigned)(a.p[i + 1] & 63) << 12) | ((unsigned)(a.p[i + 2] & 63) << 6) | (a.p[i + 3] & 63u);
            ok = v >= 0x10000 && v <= 0x10FFFF;
        }
        if (ok) { memcpy(s + i, a.p + i, k); i += k; }
        else { s[i] = '?'; i++; }
    }
    *ret = vstr(vm, s, a.n);
    free(s);
    DONE(a);
    return 0;
}

const NativeDesc lib_sslcore_fns[] = {
    {"to_text", 1, 1, sc_to_text},
    {"inflate", 1, 2, sc_inflate}, {"deflate", 1, 1, sc_deflate}, {"zstd_decode",1,2,sc_zstd}, {"zstd_encode",1,1,sc_zstd_encode}, {"brotli_encode",1,1,sc_brotli_encode}, {"brotli_decode", 1, 2, sc_brotli},
    {"hash", 2, 2, sc_hash}, {"hmac", 3, 3, sc_hmac}, {"hkdf_extract", 3, 3, sc_hkdf_extract}, {"hkdf_expand", 4, 4, sc_hkdf_expand},
    {"gcm_seal", 4, 6, sc_gcm_seal}, {"gcm_open", 4, 7, sc_gcm_open}, {"chacha_seal", 4, 6, sc_chacha_seal}, {"chacha_open", 4, 7, sc_chacha_open},
    {"aes_block", 2, 2, sc_aes_block}, {"cbc_seal", 3, 3, sc_cbc_seal}, {"cbc_record_open", 6, 6, sc_cbc_record_open}, {"chacha_hp", 2, 2, sc_chacha_hp},
    {"mlkem_keygen", 1, 1, sc_mlkem_keygen}, {"mlkem_encaps", 2, 2, sc_mlkem_encaps}, {"mlkem_decaps", 2, 2, sc_mlkem_decaps},
    {"x25519", 2, 2, sc_x25519}, {"x25519_base", 1, 1, sc_x25519_base},
    {"ed25519_pub", 1, 1, sc_ed_pub}, {"ed25519_sign", 2, 2, sc_ed_sign}, {"ed25519_verify", 3, 3, sc_ed_verify},
    {"rsa_public", 3, 3, sc_rsa_public}, {"rsa_private", 8, 8, sc_rsa_private}, {"ecdsa_verify", 5, 5, sc_ecdsa_verify}, {"ecdh", 3, 3, sc_ecdh}, {"ecdsa_sign", 3, 3, sc_ecdsa_sign}, {"ec_pub", 2, 2, sc_ec_pub},
    {"random", 1, 1, sc_random}, {"seed", 1, 1, sc_seed}, {"add_entropy", 2, 2, sc_add_entropy}, {"allow_weak_random", 0, 0, sc_allow_weak},
    {"concat", 1, 1, sc_concat}, {"eq", 2, 2, sc_eq}, {"hex", 1, 1, sc_hex}, {"unhex", 1, 1, sc_unhex}, {"from_str", 1, 1, sc_from_str}, {"to_str", 1, 1, sc_to_str},
    {NULL, 0, 0, NULL}};
