/* sp-ai: the launcher of the local AI (llama.cpp) on SprintOS. A static musl program of the Linux layer (Ring 3).
 *   sp-ai MODEL.gguf PROMPT_FILE OUT_FILE [ctx_wanted [n_predict [stop_text]]]
 *   sp-ai --verify FILE [SHA256]                the SHA-256 of a file (printed); exit 0 when it is SHA256, 9 when not
 * It makes the model fit the memory the machine really has, then runs llama-completion (the AVX2 build when the CPU has AVX2 + FMA + F16C + BMI2, the SSE4.2 build otherwise):
 *   - the context is the wanted one (8192 by default, 65536 at most), cut down to what the model was trained for and to what the free memory can hold;
 *   - the key/value cache is 6-bit (q5_1, K and V) while it fits, then V alone 4-bit (q5_1/q4_0), then both 4-bit (q4_0) when the context is big or the memory is short (flash attention is on: it is needed for a quantized V cache);
 *   - the weights are memory-mapped (no copy), never locked; the batch is small when the memory is short; the threads are the CPUs;
 *   - the prompt cache file keeps the evaluated conversation, so the next turn only reads what is new.
 * The answer goes to OUT_FILE, a line "[sp-ai] ..." with the choices goes to OUT_FILE.log. Exit codes: 0 ok, 2 model unreadable, 3 not enough memory even for 512 tokens. */
#include <cpuid.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>
#include <time.h>
#include <sys/wait.h>
#include <unistd.h>

#define BIN_DIR "/opt/ai/bin/"

/* ---- GGUF header: the numbers needed for the size of the cache ---- */
typedef struct { int64_t n_layer, n_head, n_head_kv, n_embd, n_ctx, key_len, val_len; } dims_t;
static FILE *gf;
static int rd(void *p, size_t n) { return fread(p, 1, n, gf) == n; }
static int skip_value(uint32_t t);
static int skip_str(void) { uint64_t n; if (!rd(&n, 8)) return 0; return fseek(gf, (long)n, SEEK_CUR) == 0; }
static int val_size(uint32_t t) { switch (t) { case 0: case 1: case 7: return 1; case 2: case 3: return 2; case 4: case 5: case 6: return 4; case 10: case 11: case 12: return 8; default: return 0; } }
static int skip_value(uint32_t t) {
    if (t == 8) return skip_str();
    if (t == 9) { uint32_t et; uint64_t n; if (!rd(&et, 4) || !rd(&n, 8)) return 0; for (uint64_t i = 0; i < n; ++i) if (!skip_value(et)) return 0; return 1; }
    int s = val_size(t); return s && fseek(gf, s, SEEK_CUR) == 0;
}
static int64_t read_int(uint32_t t) { int64_t v = 0; int s = val_size(t); if (!s || s > 8) return -1; uint8_t b[8] = {0}; if (!rd(b, (size_t)s)) return -1; memcpy(&v, b, (size_t)s); if (t == 4 || t == 5) { int32_t x; memcpy(&x, b, 4); if (t == 5) v = x; } return v; }
static int read_dims(const char *path, dims_t *d, char *arch, size_t acap) {
    gf = fopen(path, "rb"); if (!gf) return 0; setvbuf(gf, NULL, _IOFBF, 1 << 16);
    char magic[4]; uint32_t ver; uint64_t nt, nkv;
    if (!rd(magic, 4) || memcmp(magic, "GGUF", 4) || !rd(&ver, 4) || !rd(&nt, 8) || !rd(&nkv, 8)) { fclose(gf); return 0; }
    arch[0] = 0; memset(d, 0, sizeof *d);
    for (uint64_t i = 0; i < nkv; ++i) {
        uint64_t kl; if (!rd(&kl, 8) || kl > 200) break; char key[256]; if (!rd(key, kl)) break; key[kl] = 0;
        uint32_t t; if (!rd(&t, 4)) break;
        if (!strncmp(key, "tokenizer.", 10)) break;                  /* the numbers come before the (huge) vocabulary: stop here, seeking through it would take very long on a slow file system */
        if (!strcmp(key, "general.architecture") && t == 8) { uint64_t n; if (!rd(&n, 8)) break; size_t k = n < acap - 1 ? n : acap - 1; if (!rd(arch, k)) break; arch[k] = 0; if (n > k) fseek(gf, (long)(n - k), SEEK_CUR); continue; }
        const char *dot = strchr(key, '.'); const char *f = dot ? dot + 1 : key; int64_t *dst = NULL;
        if (arch[0] && dot && !strncmp(key, arch, (size_t)(dot - key)) && (size_t)(dot - key) == strlen(arch)) {
            if (!strcmp(f, "block_count")) dst = &d->n_layer; else if (!strcmp(f, "attention.head_count")) dst = &d->n_head; else if (!strcmp(f, "attention.head_count_kv")) dst = &d->n_head_kv;
            else if (!strcmp(f, "embedding_length")) dst = &d->n_embd; else if (!strcmp(f, "context_length")) dst = &d->n_ctx; else if (!strcmp(f, "attention.key_length")) dst = &d->key_len; else if (!strcmp(f, "attention.value_length")) dst = &d->val_len;
        }
        if (dst && val_size(t) && val_size(t) <= 8 && t != 6 && t != 12) { int64_t v = read_int(t); if (v < 0) break; *dst = v; }
        else if (!skip_value(t)) break;
    }
    fclose(gf); return d->n_layer > 0 && d->n_embd > 0;
}

static int64_t meminfo(const char *name, int64_t dflt) {
    FILE *f = fopen("/proc/meminfo", "r"); if (!f) return dflt; char l[160]; int64_t v = dflt; size_t n = strlen(name);
    while (fgets(l, sizeof l, f)) if (!strncmp(l, name, n) && l[n] == ':') { v = atoll(l + n + 1) * 1024; break; }
    fclose(f); return v;
}
static int has_avx2(void) {
    unsigned a, b, c, d; if (!__get_cpuid(1, &a, &b, &c, &d)) return 0;
    int fma = (c >> 12) & 1, f16c = (c >> 29) & 1, osx = (c >> 27) & 1, avx = (c >> 28) & 1; if (!(fma && f16c && osx && avx)) return 0;
    unsigned lo, hi; __asm__ volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0)); if ((lo & 6) != 6) return 0;     /* the OS saves the YMM registers */
    if (__get_cpuid_max(0, NULL) < 7) return 0; __cpuid_count(7, 0, a, b, c, d); return ((b >> 5) & 1) && ((b >> 8) & 1);
}


static int has_sse42(void) {                          /* the "base" build needs SSE4.2 and POPCNT; older CPUs get the "generic" build */
    unsigned a, b, c, d; if (!__get_cpuid(1, &a, &b, &c, &d)) return 0;
    return ((c >> 20) & 1) && ((c >> 23) & 1);
}
/* logical processors per physical core (1 without SMT): CPUID 0xB (Intel, new AMD) or 0x8000001E (AMD) */
static int smt_width(void) {
    unsigned a, b, c, d; if (!__get_cpuid(0, &a, &b, &c, &d)) return 1;
    unsigned maxl = a; int amd = (b == 0x68747541);
    if (amd && __get_cpuid_max(0x80000000, NULL) >= 0x8000001E) { __cpuid(0x8000001E, a, b, c, d); int w = (int)((b >> 8) & 0xff) + 1; return w < 1 ? 1 : (w > 8 ? 1 : w); }
    if (maxl >= 0xB) { for (unsigned i = 0; i < 4; ++i) { __cpuid_count(0xB, i, a, b, c, d); if (((c >> 8) & 0xff) == 1) { int w = (int)(b & 0xffff); return w < 1 ? 1 : (w > 8 ? 1 : w); } if (((c >> 8) & 0xff) == 0) break; } }
    return 1;
}

/* ---- SHA-256 (for `sp-ai --verify FILE HASH`: the check of a downloaded model, at native speed) ---- */
static const uint32_t K256[64] = {0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
 0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
 0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
 0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static void sha_block(uint32_t *h, const uint8_t *p) {
    uint32_t w[64]; for (int i = 0; i < 16; ++i) w[i] = (uint32_t)p[4*i] << 24 | (uint32_t)p[4*i+1] << 16 | (uint32_t)p[4*i+2] << 8 | p[4*i+3];
    for (int i = 16; i < 64; ++i) { uint32_t s0 = ROR(w[i-15], 7) ^ ROR(w[i-15], 18) ^ (w[i-15] >> 3), s1 = ROR(w[i-2], 17) ^ ROR(w[i-2], 19) ^ (w[i-2] >> 10); w[i] = w[i-16] + s0 + w[i-7] + s1; }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; ++i) { uint32_t t1 = hh + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K256[i] + w[i], t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c)); hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2; }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}
static int verify(const char *path, const char *want) {
    FILE *f = fopen(path, "rb"); if (!f) return 2;
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    static uint8_t buf[1 << 20]; uint64_t total = 0; size_t n, carry = 0;
    while ((n = fread(buf + carry, 1, sizeof buf - carry, f)) > 0) {
        size_t have = carry + n, i = 0; total += n;
        for (; i + 64 <= have; i += 64) sha_block(h, buf + i);
        carry = have - i; memmove(buf, buf + i, carry);
    }
    fclose(f);
    buf[carry++] = 0x80; if (carry > 56) { memset(buf + carry, 0, 64 - carry); sha_block(h, buf); carry = 0; }
    memset(buf + carry, 0, 56 - carry); uint64_t bits = total * 8; for (int i = 0; i < 8; ++i) buf[56 + i] = (uint8_t)(bits >> (56 - 8 * i)); sha_block(h, buf);
    char hex[65]; for (int i = 0; i < 8; ++i) snprintf(hex + 8 * i, 9, "%08x", h[i]);
    printf("%s\n", hex); return want && strcmp(hex, want) == 0 ? 0 : 9;
}

/* ---- server mode (SPAI_SERVER=1): llama-server keeps the model loaded in a background process on 127.0.0.1; every turn is one streamed POST /completion ---- */
#define SRV_PORT 8099
static int srv_connect(void) {
    int s = socket(AF_INET, SOCK_STREAM, 0); if (s < 0) return -1;
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(SRV_PORT); a.sin_addr.s_addr = htonl(0x7f000001);
    if (connect(s, (struct sockaddr *)&a, sizeof a)) { close(s); return -1; }
    return s;
}
static int srv_get(const char *path, char *resp, size_t cap) {
    int s = srv_connect(); if (s < 0) return -1;
    char rq[160]; int n = snprintf(rq, sizeof rq, "GET %s HTTP/1.0\r\nHost: localhost\r\n\r\n", path);
    if (write(s, rq, (size_t)n) != n) { close(s); return -1; }
    size_t have = 0; ssize_t r; while (have + 1 < cap && (r = read(s, resp + have, cap - 1 - have)) > 0) have += (size_t)r;
    resp[have] = 0; close(s); return have >= 12 ? atoi(resp + 9) : -1;
}
static int serve_turn(const char *bin, const char *model, const char *prompt, const char *out, const char *logp, const char *sctx, const char *sthr, const char *sbt, const char *sub, const char *kv, const char *vv, int npred, const char *stop) {
    char resp[512], stp[300], want[600], have[600] = ""; snprintf(stp, sizeof stp, "%s.srv", out); snprintf(want, sizeof want, "%s %s %s", model, sctx, kv);
    { FILE *sf = fopen(stp, "r"); if (sf) { int pid = 0; if (fscanf(sf, "%d ", &pid) == 1 && fgets(have, sizeof have, sf)) { have[strcspn(have, "\n")] = 0;
        if (strcmp(have, want) && pid > 1) { kill(pid, SIGTERM); for (int i = 0; i < 100 && srv_get("/health", resp, sizeof resp) >= 0; ++i) { struct timespec ts = {0, 100000000}; nanosleep(&ts, NULL); } } } fclose(sf); } }   /* another model or window: restart the server */
    if (srv_get("/health", resp, sizeof resp) < 0) {            /* not running: start it as a daemon of its own */
        pid_t p = fork();
        if (p == 0) {
            setsid(); int lg = open(logp, O_WRONLY | O_CREAT | O_APPEND, 0644); int nul = open("/dev/null", O_RDONLY);
            if (nul >= 0) dup2(nul, 0); if (lg >= 0) { dup2(lg, 1); dup2(lg, 2); }
            execl(bin, bin, "-m", model, "-c", sctx, "-t", sthr, "-b", sbt, "-ub", sub, "-fa", "on", "-ctk", kv, "-ctv", vv, "--no-warmup", "--no-webui", "--host", "127.0.0.1", "--port", "8099", "-np", "1", (char *)NULL);
            _exit(127);
        }
        fprintf(stderr, "[sp-ai] started llama-server (pid %d)\n", (int)p);
        { FILE *sf = fopen(stp, "w"); if (sf) { fprintf(sf, "%d %s\n", (int)p, want); fclose(sf); } }
    }
    int code = -1; time_t t0 = time(NULL);
    for (;;) {                                                  /* wait for the model to be loaded */
        code = srv_get("/health", resp, sizeof resp);
        if (code == 200) break;
        if (code < 0 && time(NULL) - t0 > 20 && 0) break;
        if (time(NULL) - t0 > 3600) { fprintf(stderr, "[sp-ai] server did not become ready\n"); return 5; }
        struct timespec ts = {1, 0}; nanosleep(&ts, NULL);
    }
    FILE *pf = fopen(prompt, "rb"); if (!pf) return 6;
    fseek(pf, 0, SEEK_END); long pl = ftell(pf); fseek(pf, 0, SEEK_SET);
    char *pb = malloc((size_t)pl + 1); size_t got = fread(pb, 1, (size_t)pl, pf); fclose(pf);
    size_t cap = got * 6 + 512; char *body = malloc(cap); size_t o = 0;
    o += (size_t)snprintf(body + o, cap - o, "{\"stream\":true,\"cache_prompt\":true,\"n_predict\":%d,\"temperature\":0.7,\"top_k\":40,\"top_p\":0.9,\"repeat_penalty\":1.1,\"stop\":[\"", npred);
    for (const char *q = stop; *q; ++q) { if (*q == '\n') { body[o++] = '\\'; body[o++] = 'n'; } else if (*q == '"' || *q == '\\') { body[o++] = '\\'; body[o++] = *q; } else body[o++] = *q; }
    o += (size_t)snprintf(body + o, cap - o, "\"],\"prompt\":\"");
    for (size_t i = 0; i < got; ++i) {
        unsigned char c = (unsigned char)pb[i];
        if (c == '"' || c == '\\') { body[o++] = '\\'; body[o++] = (char)c; }
        else if (c == '\n') { body[o++] = '\\'; body[o++] = 'n'; } else if (c == '\r') { body[o++] = '\\'; body[o++] = 'r'; } else if (c == '\t') { body[o++] = '\\'; body[o++] = 't'; }
        else if (c < 32) o += (size_t)snprintf(body + o, cap - o, "\\u%04x", c); else body[o++] = (char)c;
    }
    o += (size_t)snprintf(body + o, cap - o, "\"}");
    int s = srv_connect(); if (s < 0) { fprintf(stderr, "[sp-ai] cannot connect to the server\n"); return 7; }
    char hd[200]; int hn = snprintf(hd, sizeof hd, "POST /completion HTTP/1.0\r\nHost: localhost\r\nContent-Type: application/json\r\nContent-Length: %zu\r\n\r\n", o);
    if (write(s, hd, (size_t)hn) != hn) return 7;
    for (size_t w = 0; w < o;) { ssize_t r = write(s, body + w, o - w); if (r <= 0) return 7; w += (size_t)r; }
    int fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644); if (fd < 0) return 4;
    size_t lc = 1 << 16, ln = 0; char *line = malloc(lc); int in_body = 0; char c; int ntok = 0; int status = 0;
    while (read(s, &c, 1) == 1) {                               /* HTTP headers (ended by an empty line), then server-sent events: one "data: {...}" line per piece */
        if (c != '\n') { if (ln + 1 < lc) line[ln++] = c; continue; }
        line[ln] = 0; if (ln && line[ln - 1] == '\r') line[--ln] = 0;
        if (!in_body) { if (ln == 0) in_body = 1; ln = 0; continue; }
        char *k = ln > 6 && !strncmp(line, "data: ", 6) ? strstr(line, "\"content\":\"") : NULL;
        if (k) {
            char *q = k + 11; char piece[8192]; size_t pn = 0;
            while (*q && *q != '"' && pn + 4 < sizeof piece) {
                if (*q == '\\' && q[1]) {
                    ++q;
                    if (*q == 'n') piece[pn++] = '\n'; else if (*q == 't') piece[pn++] = '\t'; else if (*q == 'r') piece[pn++] = '\r';
                    else if (*q == 'u' && q[1] && q[2] && q[3] && q[4]) { unsigned v = (unsigned)strtoul((char[]){q[1], q[2], q[3], q[4], 0}, NULL, 16); q += 4;
                        if (v < 0x80) piece[pn++] = (char)v; else if (v < 0x800) { piece[pn++] = (char)(0xC0 | (v >> 6)); piece[pn++] = (char)(0x80 | (v & 63)); } else { piece[pn++] = (char)(0xE0 | (v >> 12)); piece[pn++] = (char)(0x80 | ((v >> 6) & 63)); piece[pn++] = (char)(0x80 | (v & 63)); } }
                    else piece[pn++] = *q;
                } else piece[pn++] = *q;
                ++q;
            }
            if (pn) { if (write(fd, piece, pn) < 0) status = 8; ++ntok; }
        }
        ln = 0;
    }
    close(fd); close(s); free(pb); free(body); free(line);
    fprintf(stderr, "[sp-ai] server turn finished, %d pieces\n", ntok);
    return status;
}

int main(int argc, char **argv) {
    if (argc >= 3 && !strcmp(argv[1], "--verify")) return verify(argv[2], argc > 3 ? argv[3] : NULL);
    if (argc < 4) { fprintf(stderr, "usage: sp-ai MODEL PROMPT OUT [ctx [n_predict]]\n"); return 1; }
    const char *model = argv[1], *prompt = argv[2], *out = argv[3], *stop = argc > 6 ? argv[6] : "\nUser:";
    int64_t want = argc > 4 ? atoll(argv[4]) : 8192; if (want < 512) want = 512; if (want > 65536) want = 65536;
    int npred = argc > 5 ? atoi(argv[5]) : 512; if (npred < 1) npred = 1;
    struct stat st; if (stat(model, &st) || st.st_size < 1024) { fprintf(stderr, "sp-ai: cannot read %s\n", model); return 2; }
    dims_t d; char arch[64]; int known = read_dims(model, &d, arch, sizeof arch);
    int64_t avail = meminfo("MemAvailable", meminfo("MemFree", 1024LL << 20));
    int64_t total = meminfo("MemTotal", avail);
    /* memory budget: what is free, minus a reserve for the system and the compute buffers; the weights are mapped from the file (they count, but can be dropped by the system, so only a third of them) */
    int64_t reserve = 96LL << 20, weights = st.st_size / 3;
    int low = avail < (768LL << 20);
    int64_t budget = avail - reserve - (low ? 64LL << 20 : 160LL << 20) - weights; if (budget < 0) budget = 0;
    int64_t ctx = want; if (known && d.n_ctx > 0 && ctx > d.n_ctx) ctx = d.n_ctx;
    /* right-size the window: the KV cache is allocated for the whole -c, so only ask for what this prompt and answer can use
       (prompt bytes/2 is a safe token bound for text; +64 for the template); the slider value stays the upper limit */
    { struct stat ps; if (!stat(prompt, &ps)) { int64_t need = (int64_t)ps.st_size / 2 + npred + 64; need = (need + 511) & ~511LL; if (need < 1024) need = 1024; if (need < ctx) ctx = need; } }
    const char *kv = "q5_1", *vv = "q5_1"; double bpe = 24.0 / 32.0;      /* tiers measured by perplexity (tools/linux/eval/README): q5_1/q5_1 +0.03 %, q5_1/q4_0 +1.0 %, q4_0/q4_0 +4.3 % against f16 (q8_0/q8_0 +0.07 % at 8.5 bits) */
    if (known) {
        int64_t head_kv = d.n_head_kv > 0 ? d.n_head_kv : (d.n_head > 0 ? d.n_head : 8);
        int64_t klen = d.key_len > 0 ? d.key_len : (d.n_head > 0 ? d.n_embd / d.n_head : 128), vlen = d.val_len > 0 ? d.val_len : klen;
        double per_tok = (double)d.n_layer * (double)head_kv * (double)(klen + vlen);              /* elements per token (K and V) */
        /* K is the precision-critical half: q5_1 for both (6 bits, no measurable loss) while it fits, then V alone drops to q4_0, only then both */
        if ((double)ctx * per_tok * bpe > (double)budget || ctx > 16384) { vv = "q4_0"; bpe = (24.0 + 18.0) / 64.0; }
        if ((double)ctx * per_tok * bpe > (double)budget || ctx > 32768) { kv = "q4_0"; bpe = 18.0 / 32.0; }
        int64_t fit = (int64_t)((double)budget / (per_tok * bpe)); fit &= ~255LL;
        if (ctx > fit) ctx = fit;
    }
    if (ctx < 512) { fprintf(stderr, "sp-ai: not enough memory (%lld MiB free) for %s\n", (long long)(avail >> 20), model); return 3; }
    ctx &= ~127LL; if (ctx < 512) ctx = 512;
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN); if (ncpu < 1) ncpu = 1; if (ncpu > 16) ncpu = 16;
    int avx2 = has_avx2(), sse42 = has_sse42();
    const char *tier = avx2 ? "avx2" : (sse42 ? "base" : "generic"), *tname = avx2 ? "AVX2" : (sse42 ? "SSE4.2" : "x86-64");
    /* threads = physical cores: SMT siblings share the vector units, so the extra threads only add contention and memory use */
    { int w = smt_width(); long phys = ncpu / w; if (phys < 1) phys = 1; const char *e = getenv("SPAI_THREADS"); if (e && atol(e) > 0) phys = atol(e); ncpu = phys; }
    char bin[128], sctx[24], sthr[16], snp[16], sub[16], sbt[16], cache[256], logp[256];
    { const char *bd = getenv("SPAI_BIN"); snprintf(bin, sizeof bin, "%sllama-completion-%s", bd ? bd : BIN_DIR, tier); }
    snprintf(sctx, sizeof sctx, "%lld", (long long)ctx); snprintf(sthr, sizeof sthr, "%ld", ncpu); snprintf(snp, sizeof snp, "%d", npred);
    /* the compute buffers grow with the micro-batch: 32 when short of memory, 64 below 1.5 GiB, else 128 */
    int ubv = low ? 32 : (avail < (1536LL << 20) ? 64 : 128);
    snprintf(sub, sizeof sub, "%d", ubv); snprintf(sbt, sizeof sbt, "%d", low ? 128 : (avail < (1536LL << 20) ? 256 : 512));
    snprintf(cache, sizeof cache, "%s.cache", out); snprintf(logp, sizeof logp, "%s.log", out);
    fprintf(stderr, "[sp-ai] %s ctx %lld kv %s free %lld MiB, starting %s\n", tname, (long long)ctx, kv, (long long)(avail >> 20), bin);
    FILE *lf = fopen(logp, "w");
    if (lf) { fprintf(lf, "[sp-ai] %s, ctx %lld (wanted %lld), kv %s/%s, threads %ld, batch %s/%s, free %lld MiB of %lld MiB, model %lld MiB%s\n", tname, (long long)ctx, (long long)want, kv, vv, ncpu, sbt, sub, (long long)(avail >> 20), (long long)(total >> 20), (long long)(st.st_size >> 20), known ? "" : " (no GGUF dims)"); fclose(lf); }
    char sbin[128]; { const char *bd = getenv("SPAI_BIN"); snprintf(sbin, sizeof sbin, "%sllama-server-%s", bd ? bd : BIN_DIR, tier); }
    const char *use = getenv("SPAI_SERVER");                    /* the server is the default whenever it is installed; SPAI_SERVER=0 runs llama-completion once per turn instead */
    if (use ? strcmp(use, "0") != 0 : access(sbin, X_OK) == 0) {
        return serve_turn(sbin, model, prompt, out, logp, sctx, sthr, sbt, sub, kv, vv, npred, stop);
    }
    int fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644); if (fd < 0) return 4;
    int lg = open(logp, O_WRONLY | O_APPEND);
    pid_t p = fork();
    if (p == 0) {
        dup2(fd, 1); if (lg >= 0) dup2(lg, 2);
        execl(bin, bin, "-m", model, "-f", prompt, "-n", snp, "-c", sctx, "-t", sthr, "-b", sbt, "-ub", sub, "-fa", "on", "-ctk", kv, "-ctv", vv, "--no-warmup", "-no-cnv", "--no-display-prompt",
              "--temp", "0.7", "--top-k", "40", "--top-p", "0.9", "--repeat-penalty", "1.1", "--prompt-cache", cache, "--prompt-cache-all", "-r", stop, (char *)NULL);
        _exit(127);
    }
    int status = 0; waitpid(p, &status, 0); close(fd);
    fprintf(stderr, "[sp-ai] finished, status %d\n", status);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
