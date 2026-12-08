/* BearSSL handshake and bulk-transfer speed, client and server both in this process through in-memory buffers (the same arrangement as sprintssl_bench.sp).
 *   cc -O2 -I<bearssl>/inc tools/bench_tls/bearssl_bench.c <bearssl>/build/libbearssl.a -o bearssl_bench && ./bearssl_bench sprintssl/tests/data/interop [HANDSHAKES]
 * TLS 1.2 only, TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, the same certificate chain as the Sprint run. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "bearssl.h"

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static unsigned char *slurp(const char *dir, const char *name, size_t *n) {
    char p[512]; snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(1); }
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc(len); if (fread(b, 1, len, f) != (size_t)len) exit(1); fclose(f); *n = len; return b;
}
typedef struct { unsigned char *d; size_t n; } Blob;
typedef struct { Blob objs[8]; int cnt; const char *want0, *want1; } Pem;
static void sink(void *ctx, const void *b, size_t n) {
    Blob *o = ctx; o->d = realloc(o->d, o->n + n); memcpy(o->d + o->n, b, n); o->n += n;
}
/* every object of the PEM text whose name is CERTIFICATE or PRIVATE KEY */
static void pem_all(const unsigned char *t, size_t n, Pem *out) {
    br_pem_decoder_context pc; br_pem_decoder_init(&pc);
    Blob cur = {0, 0}; int in = 0;
    while (n > 0) {
        size_t k = br_pem_decoder_push(&pc, t, n); t += k; n -= k;
        switch (br_pem_decoder_event(&pc)) {
        case BR_PEM_BEGIN_OBJ: cur.d = NULL; cur.n = 0; br_pem_decoder_setdest(&pc, sink, &cur); in = 1; break;
        case BR_PEM_END_OBJ: if (in) { out->objs[out->cnt++] = cur; in = 0; } break;
        case BR_PEM_ERROR: fprintf(stderr, "pem error\n"); exit(1);
        }
    }
}
static void dn_sink(void *ctx, const void *b, size_t n) { sink(ctx, b, n); }

static br_x509_trust_anchor TA;
static br_x509_certificate CHAIN[4]; static size_t NCHAIN;
static br_skey_decoder_context SK;

/* move bytes from one engine's output to the other's input; returns the number of bytes moved */
static size_t pump(br_ssl_engine_context *a, br_ssl_engine_context *b) {
    size_t tot = 0, n;
    unsigned char *p;
    while ((p = br_ssl_engine_sendrec_buf(a, &n)) != NULL) {
        size_t m; unsigned char *q = br_ssl_engine_recvrec_buf(b, &m);
        if (!q) break;
        if (n > m) n = m;
        memcpy(q, p, n); br_ssl_engine_recvrec_ack(b, n); br_ssl_engine_sendrec_ack(a, n); tot += n;
    }
    return tot;
}
static void run_until(br_ssl_engine_context *c, br_ssl_engine_context *s, unsigned want) {
    for (int i = 0; i < 1000; i++) {
        unsigned cs = br_ssl_engine_current_state(c), ss = br_ssl_engine_current_state(s);
        if (cs & BR_SSL_CLOSED || ss & BR_SSL_CLOSED) { fprintf(stderr, "closed, err c=%d s=%d\n", br_ssl_engine_last_error(c), br_ssl_engine_last_error(s)); exit(1); }
        if ((cs & want) && (ss & BR_SSL_RECVAPP) == 0 && want == BR_SSL_SENDAPP && (ss & BR_SSL_SENDAPP)) return;
        if (want != BR_SSL_SENDAPP && (cs & want)) return;
        size_t m = pump(c, s) + pump(s, c);
        if (!m && !(cs & BR_SSL_SENDAPP)) { }
    }
}

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : "sprintssl/tests/data/interop";
    int N = argc > 2 ? atoi(argv[2]) : 200;
    size_t n;
    unsigned char *t;
    Pem r = {0}, ch = {0}, ky = {0};
    t = slurp(dir, "root.pem", &n); pem_all(t, n, &r);
    t = slurp(dir, "ec.pem", &n); pem_all(t, n, &ch);
    t = slurp(dir, "ec.key", &n); pem_all(t, n, &ky);
    for (int i = 0; i < ch.cnt; i++) { CHAIN[i].data = ch.objs[i].d; CHAIN[i].data_len = ch.objs[i].n; NCHAIN++; }
    /* trust anchor from the root certificate */
    br_x509_decoder_context xc; Blob dn = {0, 0};
    br_x509_decoder_init(&xc, dn_sink, &dn);
    br_x509_decoder_push(&xc, r.objs[0].d, r.objs[0].n);
    br_x509_pkey *pk = br_x509_decoder_get_pkey(&xc);
    TA.dn.data = dn.d; TA.dn.len = dn.n; TA.flags = BR_X509_TA_CA; TA.pkey = *pk;
    if (pk->key_type == BR_KEYTYPE_EC) { TA.pkey.key.ec.q = malloc(pk->key.ec.qlen); memcpy((void *)TA.pkey.key.ec.q, pk->key.ec.q, pk->key.ec.qlen); }
    else { TA.pkey.key.rsa.n = malloc(pk->key.rsa.nlen); memcpy((void *)TA.pkey.key.rsa.n, pk->key.rsa.n, pk->key.rsa.nlen); TA.pkey.key.rsa.e = malloc(pk->key.rsa.elen); memcpy((void *)TA.pkey.key.rsa.e, pk->key.rsa.e, pk->key.rsa.elen); }
    br_skey_decoder_init(&SK); br_skey_decoder_push(&SK, ky.objs[0].d, ky.objs[0].n);
    if (br_skey_decoder_key_type(&SK) != BR_KEYTYPE_EC) { fprintf(stderr, "key is not EC\n"); return 1; }

    static unsigned char cbuf[BR_SSL_BUFSIZE_BIDI], sbuf[BR_SSL_BUFSIZE_BIDI];
    static const uint16_t suites[] = {BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256};
    br_ssl_client_context cc; br_x509_minimal_context xm; br_ssl_server_context sc;
    double t0 = now();
    for (int i = 0; i < N; i++) {
        br_ssl_client_init_full(&cc, &xm, &TA, 1);
        br_ssl_engine_set_versions(&cc.eng, BR_TLS12, BR_TLS12);
        br_ssl_engine_set_suites(&cc.eng, suites, 1);
        br_ssl_engine_set_buffer(&cc.eng, cbuf, sizeof cbuf, 1);
        br_ssl_server_init_full_ec(&sc, CHAIN, NCHAIN, BR_KEYTYPE_EC, br_skey_decoder_get_ec(&SK));
        br_ssl_engine_set_versions(&sc.eng, BR_TLS12, BR_TLS12);
        br_ssl_engine_set_buffer(&sc.eng, sbuf, sizeof sbuf, 1);
        br_ssl_client_reset(&cc, "interop.test", 0);
        br_ssl_server_reset(&sc);
        for (int k = 0; k < 100; k++) {
            if (br_ssl_engine_current_state(&cc.eng) & BR_SSL_CLOSED || br_ssl_engine_current_state(&sc.eng) & BR_SSL_CLOSED) { fprintf(stderr, "handshake failed c=%d s=%d x=%d\n", br_ssl_engine_last_error(&cc.eng), br_ssl_engine_last_error(&sc.eng), 0); return 1; }
            if ((br_ssl_engine_current_state(&cc.eng) & BR_SSL_SENDAPP) && (br_ssl_engine_current_state(&sc.eng) & BR_SSL_SENDAPP)) break;
            pump(&cc.eng, &sc.eng); pump(&sc.eng, &cc.eng);
        }
        if (!(br_ssl_engine_current_state(&cc.eng) & BR_SSL_SENDAPP)) { fprintf(stderr, "no handshake\n"); return 1; }
    }
    double dt = now() - t0;
    printf("handshake (client + server, TLS 1.2, ECDHE, ECDSA P-256, AES-128-GCM): %.3f ms each, %.1f /s\n", dt / N * 1000, N / dt);

    /* bulk: the client sends 16000-byte chunks, the server echoes them */
    unsigned char chunk[16000]; memset(chunk, 0x5a, sizeof chunk);
    size_t total = 0, want = 8u * 1024 * 1024;
    double t1 = now();
    while (total < want) {
        size_t m; unsigned char *p = br_ssl_engine_sendapp_buf(&cc.eng, &m);
        if (m > sizeof chunk) m = sizeof chunk;
        memcpy(p, chunk, m); br_ssl_engine_sendapp_ack(&cc.eng, m); br_ssl_engine_flush(&cc.eng, 0);
        size_t got = 0;
        while (got < m) {
            pump(&cc.eng, &sc.eng);
            size_t k; unsigned char *q = br_ssl_engine_recvapp_buf(&sc.eng, &k);
            if (q) { size_t w; unsigned char *sp = br_ssl_engine_sendapp_buf(&sc.eng, &w); if (w > k) w = k; memcpy(sp, q, w); br_ssl_engine_recvapp_ack(&sc.eng, w); br_ssl_engine_sendapp_ack(&sc.eng, w); br_ssl_engine_flush(&sc.eng, 0); }
            pump(&sc.eng, &cc.eng);
            q = br_ssl_engine_recvapp_buf(&cc.eng, &k);
            if (q) { br_ssl_engine_recvapp_ack(&cc.eng, k); got += k; }
        }
        total += m;
    }
    double dt2 = now() - t1;
    printf("bulk (client write + server read + server write + client read, 4 record passes per byte): %.1f MiB/s of payload\n", total / dt2 / 1048576);
    return 0;
}
