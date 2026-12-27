/* _snd: sound for the love module: files to samples (snd_dec.inc), sources that play, their place in space, filters and effects (snd_fx.inc),
 * and the mix of them all, sent to the sound card (ALSA by dlopen, waveOut on Windows) by a thread of its own, or, without a card, just
 * moved on by the clock of the program (tick), so that a program without sound output runs the same way.
 * The behaviour of a source follows LÖVE's use of OpenAL: a playing source has one of 64 voices, streams keep 8 decoded buffers ahead.
 *   open(bytes, kind or nil, buffer size) -> decoder or nil;  samples(decoder) -> typed.u8 with all that is left
 *   decoder: info() -> [rate, channels, bits, frames, frames now], decode() -> typed.u8 or nil, seek(seconds), clone(), finished()
 *   source(bytes or decoder, rate, bits, channels, buffers) -> source; bytes nil: one that is fed by queue
 *   source: play pause stop playing valid seek(offset, in samples?) tell(in samples?) length() set(what, typed.f64) queue(bytes, from, count)
 *           free() clone() loop(on) filter(kind, gain, low, high) send(slot, effect or -1, kind, gain, low, high)
 *   video(bytes) -> an Ogg file's Theora video or nil: info() -> [width, height, frames, rate over, rate under], frame(k, canvas, smooth) paints it, plane(k, i) -> typed.u8
 *   listener(what, typed.f64), effect(slot, kind, volume, typed.f64), device() -> bool, tick(seconds), voices(), quiet(), record(on) -> typed.u8 or nil */
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif
#include "../sp.h"
#include "snd_dec.inc"
#include "canvas.h"
#include "snd_theora.inc"
#if defined(__wasm__)
#define SND_THREAD 0
#elif defined(_WIN32)
#define SND_THREAD 1
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#else
#define SND_THREAD 1
#include <dlfcn.h>
#include <pthread.h>
#endif
#if defined(__ANDROID__)
#include <aaudio/AAudio.h>
#include <stdatomic.h>
static atomic_int app_paused;   /* the app is not in front: nothing is mixed, so what plays stays where it is */
void snd_app_paused(int on) { atomic_store(&app_paused, on); }
#endif
#define RATE 44100
#define BLOCK 512
#include "snd_fx.inc"

/* ---- one lock for everything here ---- */
#if !SND_THREAD
static void lock(void) {}
static void unlock(void) {}
#elif defined(_WIN32)
static SRWLOCK mutex = SRWLOCK_INIT;
static void lock(void) { AcquireSRWLockExclusive(&mutex); }
static void unlock(void) { ReleaseSRWLockExclusive(&mutex); }
#else
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static void lock(void) { pthread_mutex_lock(&mutex); }
static void unlock(void) { pthread_mutex_unlock(&mutex); }
#endif

/* ---- buffers and sources ---- */
typedef struct { int refs, frames, ch, bits; uint8_t b[]; } Buf;
static void buf_drop(Buf *b) { if (b && --b->refs == 0) free(b); }
enum { S_STATIC, S_STREAM, S_QUEUE };
enum { P_INITIAL, P_PLAYING, P_PAUSED, P_STOPPED };
enum { V_PITCH, V_VOLUME, V_LIMITS, V_POSITION, V_VELOCITY, V_DIRECTION, V_CONE, V_RELATIVE, V_DISTANCES, V_ROLLOFF, V_AIR };
#define SENDS 64
typedef struct { int fx, kind; float gain, low, high; Biquad lo, hi; } Send;     /* fx -1: goes nowhere */
typedef struct Src {
    int refs, type, rate, ch, bits, loop;
    int valid, state;                       /* valid: it has a voice */
    Buf *whole;
    Dec *dec;
    Buf *q[64];                             /* q[0 .. nq): queued to play, cur the one that sounds, off its position */
    int nq, cur, off, nbuf, unused, to_loop;
    float frac;
    int64_t offset, queued;                 /* what LÖVE calls offsetSamples; bytes in the queue */
    int decbuf;
    Buf *wait[64];                          /* fed before it played */
    int nwait;
    float pitch, vol, lo, hi, pos[3], vel[3], dir[3], cone[4], ref, maxd, roll, air;
    int relative;
    float gl, gr, hist[8];                  /* gains at the end of the block before, -1: none yet; the last frame that sounded */
    Send direct, send[SENDS];
    int nsend;
    Biquad airf;
} Src;
#define VOICES 64
#define EFFECTS 64
static struct {
    Src *voice[VOICES];
    int nvoice, model;
    float vol, pos[3], vel[3], front[3], up[3], doppler;
    Fx *fx[EFFECTS];
    int running, stop, ready;               /* the output thread */
    double owed;                            /* frames the clock has moved on and nobody has mixed yet */
    int16_t *rec;                           /* what was mixed, for tests */
    size_t nrec, caprec;
    int recording;
} S = {.vol = 1, .model = 2, .front = {0, 0, -1}, .up = {0, 1, 0}, .doppler = 1};

static void src_drop(Src *s) {
    if (!s || --s->refs > 0) return;
    for (int i = 0; i < s->nq; i++) buf_drop(s->q[i]);
    for (int i = 0; i < s->nwait; i++) buf_drop(s->wait[i]);
    buf_drop(s->whole);
    dec_drop(s->dec);
    free(s);
}
static int64_t play_offset(const Src *s) {
    int64_t n = 0;
    if (s->state == P_STOPPED || s->state == P_INITIAL) return s->state == P_INITIAL ? s->off : 0;
    for (int i = 0; i < s->cur; i++) n += s->q[i]->frames;
    return n + s->off;
}
/* one more decoded buffer at the end of the queue; 0 when the file is over */
static int stream_more(Src *s) {
    Buf *b = malloc(sizeof *b + (size_t)s->decbuf);
    if (!b) return 0;
    const int n = dec_read(s->dec, b->b, s->decbuf), size = s->bits / 8 * s->ch;
    if (s->to_loop > 0 && --s->to_loop == 0) s->offset = 0;
    if (s->dec->eof && s->loop) {
        s->to_loop = s->nq > s->cur ? s->nq - s->cur : s->nbuf - s->cur;
        dec_seek(s->dec, 0);
    }
    if (n < size) { free(b); return 0; }
    b->refs = 1;
    b->frames = n / size;
    b->ch = s->ch;
    b->bits = s->bits;
    s->q[s->nq++] = b;
    s->unused--;
    return 1;
}
static void queue_place(Src *s, int64_t at) {       /* AL_SAMPLE_OFFSET; one that is out of range changes nothing */
    int64_t k = at;
    for (int i = 0; i < s->nq; i++) { if (k < s->q[i]->frames) { s->cur = i; s->off = (int)k; s->frac = 0; return; } k -= s->q[i]->frames; }
}
static void src_begin(Src *s) {
    s->cur = s->off = 0;
    s->frac = 0;
    s->gl = s->gr = -1;
    memset(s->hist, 0, sizeof s->hist);
    if (s->type == S_STATIC) { s->q[0] = s->whole; s->whole->refs++; s->nq = 1; }
    else if (s->type == S_STREAM) { while (s->unused > 0 && stream_more(s)) if (s->dec->eof) break; }
    else {
        for (int i = 0; i < s->nwait; i++) s->q[s->nq++] = s->wait[i];
        s->nwait = 0;
    }
    queue_place(s, s->offset);
    s->state = s->nq ? P_PLAYING : P_STOPPED;
}
static void src_end(Src *s) {                       /* gives the voice back */
    if (!s->valid) return;
    if (s->type == S_STREAM) dec_seek(s->dec, 0);
    if (s->type != S_STATIC) s->unused += s->nq;
    for (int i = 0; i < s->nq; i++) buf_drop(s->q[i]);
    s->nq = s->cur = s->off = 0;
    s->queued = 0;
    s->to_loop = 0;
    s->valid = 0;
    s->offset = 0;
    s->state = P_INITIAL;
    for (int i = 0; i < S.nvoice; i++) if (S.voice[i] == s) { memmove(&S.voice[i], &S.voice[i + 1], (size_t)(S.nvoice - i - 1) * sizeof(Src *)); S.nvoice--; src_drop(s); break; }
}
static int src_play(Src *s) {
    if (s->valid) {
        if (s->state != P_PLAYING) {
            if (s->state == P_STOPPED) { s->cur = s->off = 0; s->frac = 0; }
            s->state = s->nq ? P_PLAYING : P_STOPPED;
            if (s->type == S_STREAM && s->unused == s->nbuf) src_end(s);
        }
        return 1;
    }
    if (S.nvoice == VOICES) return 0;
    S.voice[S.nvoice++] = s;
    s->refs++;
    s->valid = 1;
    src_begin(s);
    if (s->type == S_STREAM && s->state != P_PLAYING) { src_end(s); return 0; }
    if (s->type != S_STREAM) s->offset = 0;
    return 1;
}
/* what LÖVE's pool thread does every few milliseconds */
static int src_update(Src *s) {
    if (s->type == S_STATIC) return s->state != P_STOPPED;
    if (s->type == S_STREAM && s->state == P_STOPPED && !s->loop && s->dec->eof) return 0;
    const int done = s->state == P_STOPPED ? s->nq : s->cur;
    for (int i = 0; i < done; i++) {
        if (s->type == S_STREAM) s->offset += s->q[i]->frames;
        else s->queued -= (int64_t)s->q[i]->frames * s->ch * (s->bits / 8);
        buf_drop(s->q[i]);
    }
    if (done) {
        memmove(s->q, s->q + done, (size_t)(s->nq - done) * sizeof *s->q);
        s->nq -= done;
        s->cur = 0;
        s->unused += done;
        if (s->state == P_STOPPED) s->off = 0;
    }
    if (s->type == S_STREAM) { while (s->unused > 0 && stream_more(s)) {} return 1; }
    return s->state != P_STOPPED;
}
static float frame_at(const Buf *b, int i, int c) {
    if (b->bits == 8) return ((float)b->b[i * b->ch + c] - 128.0f) / 128.0f;
    int16_t v;
    memcpy(&v, b->b + (size_t)(i * b->ch + c) * 2, 2);
    return (float)v / 32768.0f;
}
static float length3(const float *v) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
/* loudness left and right, how much of the highs is left, and the pitch, all from where the source is (OpenAL 1.1, 3.4 - 3.5.2) */
static void src_place(const Src *s, float *gl, float *gr, float *all, float *high, float *pitch) {
    *high = 1;
    *pitch = s->pitch;
    float g = s->vol;
    if (s->ch > 1) {
        g = (g < s->lo ? s->lo : g > s->hi ? s->hi : g) * S.vol;
        *gl = *gr = *all = g;
        return;
    }
    float d[3], side[3];
    for (int i = 0; i < 3; i++) d[i] = s->pos[i] - (s->relative ? 0 : S.pos[i]);
    const float dist = length3(d), ref = s->ref, roll = s->roll;
    float at = dist;
    const int model = S.model;                      /* none inverse inverseclamped linear linearclamped exponent exponentclamped */
    if (model > 0 && (model & 1) == 0) at = at < ref ? ref : at > s->maxd ? s->maxd : at;
    if (model == 1 || model == 2) { const float k = ref + roll * (at - ref); if (ref > 0 && k > 0) g *= ref / k; }
    else if (model == 3 || model == 4) { if (s->maxd > ref) { const float k = 1 - roll * (at - ref) / (s->maxd - ref); g *= k > 0 ? k : 0; } }
    else if (model >= 5 && at > 0 && ref > 0) g *= powf(at / ref, -roll);
    const float dl = length3(s->dir);
    if (dl > 0 && dist > 0 && s->cone[0] < 360) {
        const float c = -dot3(d, s->dir) / (dist * dl), ang = 2 * acosf(c > 1 ? 1 : c < -1 ? -1 : c) * 57.29578f;
        if (ang > s->cone[1]) { g *= s->cone[2]; *high = s->cone[3]; }
        else if (ang > s->cone[0]) { const float t = (ang - s->cone[0]) / (s->cone[1] - s->cone[0]); g *= 1 + t * (s->cone[2] - 1); *high = 1 + t * (s->cone[3] - 1); }
    }
    g = (g < s->lo ? s->lo : g > s->hi ? s->hi : g) * S.vol;
    if (s->air > 0 && at > ref) *high *= powf(0.994f, s->air * (at - ref));
    if (S.doppler > 0 && dist > 0) {
        const float ss = 343.3f / S.doppler;
        float vls = 0, vss = 0;
        for (int i = 0; i < 3; i++) { vls -= d[i] * (s->relative ? 0 : S.vel[i]) / dist; vss -= d[i] * s->vel[i] / dist; }
        vls = vls < ss ? vls : ss;
        vss = vss < ss ? vss : ss;
        const float up = ss - vls, down = ss - vss;
        *pitch *= down > 0.001f * ss ? up / down : 1000;
    }
    /* two speakers as OpenAL Soft drives them: each hears half of everything and more of its own side, and the 60 degrees in front are spread to 90 */
    float x = 0, y = 0, z = -1;
    if (dist > 0.0001f) {
        if (s->relative) { x = d[0] / dist; y = d[1] / dist; z = d[2] / dist; }
        else {
            side[0] = S.front[1] * S.up[2] - S.front[2] * S.up[1];
            side[1] = S.front[2] * S.up[0] - S.front[0] * S.up[2];
            side[2] = S.front[0] * S.up[1] - S.front[1] * S.up[0];
            const float n = length3(side), m = length3(S.front);
            if (n > 0 && m > 0) {
                x = dot3(side, d) / (n * dist);
                z = -dot3(S.front, d) / (m * dist);
                y = 1 - x * x - z * z;
                y = y > 0 ? sqrtf(y) : 0;
            }
        }
    }
    const float flat = sqrtf(1 - (y * y < 1 ? y * y : 1));
    float az = atan2f(x, -z);
    if (fabsf(az) < 1.5707963f) az = copysignf(fabsf(az) * 1.5f < 1.5707963f ? fabsf(az) * 1.5f : 1.5707963f, az);
    const float ahead = 0.5f + 0.0957f * cosf(az) * flat, aside = 0.5f * sinf(az) * flat;
    *gl = g * (ahead - aside > 0 ? ahead - aside : 0);
    *gr = g * (ahead + aside);
    *all = g;
}
static int filter_on(Send *f) {
    if (f->kind == 0) return 0;
    if (f->kind != 1 && f->low < 0.999f) biquad_set(&f->lo, SHELF_LOW, 250, f->low * f->low, 0);
    if (f->kind != 2 && f->high < 0.999f) biquad_set(&f->hi, SHELF_HIGH, 5000, f->high * f->high, 0);
    return 1;
}
static float filtered(Send *f, int c, float v) {
    if (f->kind != 1 && f->low < 0.999f) v = biquad(&f->lo, c, v);
    if (f->kind != 2 && f->high < 0.999f) v = biquad(&f->hi, c, v);
    return v * f->gain;
}
/* n frames of the source: onto out and the effects, or (out NULL) only moved on. A frame between two samples comes from a curve through four */
static void src_mix(Src *s, float *out, int n) {
    float gl, gr, all, high, pitch;
    src_place(s, &gl, &gr, &all, &high, &pitch);
    double step = (double)pitch * s->rate / RATE;
    if (!(step > 0.00001)) step = 0.00001;
    if (step > 255) step = 255;
    const int stereo = s->ch > 1, bend = high < 0.999f, direct = filter_on(&s->direct);
    if (s->gl < 0) { s->gl = gl; s->gr = gr; }
    const float dgl = (gl - s->gl) / (float)n, dgr = (gr - s->gr) / (float)n;
    if (bend) biquad_set(&s->airf, SHELF_HIGH, 5000, high * high, 0);
    int sends = 0;
    for (int k = 0; k < s->nsend && out; k++) if (s->send[k].fx >= 0 && S.fx[s->send[k].fx] && S.fx[s->send[k].fx]->kind) { (void)filter_on(&s->send[k]); sends++; }
    if (!out) {                                     /* only how far it goes */
        double go = (double)s->frac + step * n;
        while (s->state == P_PLAYING) {
            const int left = s->q[s->cur]->frames - s->off;
            if (go < left) { s->off += (int)go; s->frac = (float)(go - floor(go)); return; }
            go -= left;
            s->off = 0;
            if (s->type == S_STATIC && s->loop) { go = fmod(go, s->q[0]->frames); continue; }
            if (++s->cur >= s->nq) {
                s->cur = 0;
                if (s->type == S_STREAM && s->unused < s->nbuf) { s->cur = s->nq; s->state = P_STOPPED; (void)src_update(s); if (s->nq) { s->state = P_PLAYING; s->cur = 0; continue; } }
                s->state = P_STOPPED;
            }
        }
        return;
    }
    float frac = s->frac, g0 = s->gl, g1 = s->gr;
    for (int i = 0; i < n && s->state == P_PLAYING; i++, g0 += dgl, g1 += dgr) {
        const Buf *b = s->q[s->cur];
        float v[2];
        for (int c = 0; c <= stereo; c++) {
            float p[4] = {s->hist[c], frame_at(b, s->off, c), 0, 0};
            for (int k = 1; k < 3; k++) {
                const Buf *w = b;
                int o = s->off + k, q = s->cur;
                while (w && o >= w->frames) {
                    o -= w->frames;
                    if (s->type == S_STATIC && s->loop) continue;
                    w = ++q < s->nq ? s->q[q] : NULL;
                }
                p[1 + k] = w ? frame_at(w, o, c) : 0;
            }
            if (s->off > 0) p[0] = frame_at(b, s->off - 1, c);
            const float a = -0.5f * p[0] + 1.5f * p[1] - 1.5f * p[2] + 0.5f * p[3], e = p[0] - 2.5f * p[1] + 2 * p[2] - 0.5f * p[3];
            v[c] = ((a * frac + e) * frac + 0.5f * (p[2] - p[0])) * frac + p[1];
            if (s->ch > 2) for (int m = 2; m < s->ch; m++) if (m != 3 && (m & 1) == c % 2) v[c] += 0.7f * frame_at(b, s->off, m);
        }
        if (!stereo) v[1] = v[0];
        if (bend) { v[0] = biquad(&s->airf, 0, v[0]); v[1] = stereo ? biquad(&s->airf, 1, v[1]) : v[0]; }
        if (sends) for (int k = 0; k < s->nsend; k++) if (s->send[k].fx >= 0 && S.fx[s->send[k].fx]) {
            Fx *f = S.fx[s->send[k].fx];
            const float w = filtered(&s->send[k], 0, v[0]), w1 = stereo ? filtered(&s->send[k], 1, v[1]) : 0;
            f->in[0][i] += w * g0;
            f->in[1][i] += (stereo ? w1 : w) * g1;
            f->in[2][i] += (w + w1) * all;
        }
        if (direct) { v[0] = filtered(&s->direct, 0, v[0]); v[1] = stereo ? filtered(&s->direct, 1, v[1]) : v[0]; }
        out[2 * i] += v[0] * g0;
        out[2 * i + 1] += v[1] * g1;
        const double to = (double)frac + step;
        int go = (int)to;
        frac = (float)(to - go);
        while (go > 0 && s->state == P_PLAYING) {
            const Buf *w = s->q[s->cur];
            if (s->off + go < w->frames) {
                s->off += go;
                break;
            }
            go -= w->frames - s->off;
            for (int c = 0; c <= stereo; c++) s->hist[c] = frame_at(w, w->frames - 1, c);
            s->off = 0;
            if (s->type == S_STATIC && s->loop) { if (go < w->frames) { s->off = go; go = 0; } else continue; break; }
            if (++s->cur >= s->nq) {
                s->state = P_STOPPED;
                s->cur = 0;
            }
        }
    }
    s->frac = frac;
    s->gl = gl;
    s->gr = gr;
}
static void update_all(void) { for (int i = 0; i < S.nvoice;) { Src *s = S.voice[i]; if (src_update(s)) i++; else src_end(s); } }
/* the next n <= BLOCK frames */
static void mix(int16_t *out, int n) {
    float m[BLOCK * 2] = {0};
    update_all();
    int fx = 0;
    for (int i = 0; i < EFFECTS; i++) if (S.fx[i] && S.fx[i]->kind) { memset(S.fx[i]->in, 0, sizeof S.fx[i]->in); fx = 1; }
    for (int i = 0; i < S.nvoice; i++) if (S.voice[i]->state == P_PLAYING) src_mix(S.voice[i], out ? m : NULL, n);
    if (!out) return;
    if (fx) for (int i = 0; i < EFFECTS; i++) if (S.fx[i] && S.fx[i]->kind) fx_run(S.fx[i], m, n);
    for (int i = 0; i < n * 2; i++) { const float v = m[i] * 32767.0f; out[i] = (int16_t)(v >= 32767.0f ? 32767 : v <= -32768.0f ? -32768 : (int)lrintf(v)); }
}

/* ---- the card ---- */
#if SND_THREAD && defined(_WIN32)
static DWORD WINAPI output(LPVOID none) {
    (void)none;
    typedef MMRESULT(WINAPI * OpenFn)(LPHWAVEOUT, UINT, LPCWAVEFORMATEX, DWORD_PTR, DWORD_PTR, DWORD);
    typedef MMRESULT(WINAPI * HdrFn)(HWAVEOUT, LPWAVEHDR, UINT);
    HMODULE lib = LoadLibraryA("winmm.dll");
    OpenFn open = NULL;
    HdrFn prepare = NULL, put = NULL;
    if (lib) {
        FARPROC a = GetProcAddress(lib, "waveOutOpen"), b = GetProcAddress(lib, "waveOutPrepareHeader"), c = GetProcAddress(lib, "waveOutWrite");
        memcpy(&open, &a, sizeof open);
        memcpy(&prepare, &b, sizeof prepare);
        memcpy(&put, &c, sizeof put);
    }
    WAVEFORMATEX f = {WAVE_FORMAT_PCM, 2, RATE, RATE * 4, 4, 16, 0};
    HWAVEOUT dev = NULL;
    HANDLE ev = CreateEventA(NULL, FALSE, FALSE, NULL);
    const int ok = open && prepare && put && ev && open(&dev, WAVE_MAPPER, &f, (DWORD_PTR)ev, 0, CALLBACK_EVENT) == MMSYSERR_NOERROR;
    lock();
    S.ready = ok ? 1 : -1;
    unlock();
    if (!ok) return 0;
    static int16_t mem[4][BLOCK * 2];
    static WAVEHDR h[4];
    for (int i = 0; i < 4; i++) { h[i].lpData = (LPSTR)mem[i]; h[i].dwBufferLength = sizeof mem[i]; (void)prepare(dev, &h[i], sizeof h[i]); h[i].dwFlags |= WHDR_DONE; }
    for (int i = 0;; i = (i + 1) & 3) {
        while (!(h[i].dwFlags & WHDR_DONE)) (void)WaitForSingleObject(ev, 100);
        lock();
        mix(mem[i], BLOCK);
        unlock();
        h[i].dwFlags &= ~(DWORD)WHDR_DONE;
        (void)put(dev, &h[i], sizeof h[i]);
    }
}
static int output_start(void) { HANDLE t = CreateThread(NULL, 0, output, NULL, 0, NULL); if (!t) return 0; CloseHandle(t); return 1; }
static void nap(void) { Sleep(1); }
#elif SND_THREAD && defined(__ANDROID__)
static AAudioStream *stream_open(void) {
    AAudioStreamBuilder *b = NULL;
    AAudioStream *s = NULL;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return NULL;
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setSampleRate(b, RATE);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    if (AAudioStreamBuilder_openStream(b, &s) != AAUDIO_OK) s = NULL;
    (void)AAudioStreamBuilder_delete(b);
    if (!s) return NULL;
    /* what is queued is heard late: four blocks (46 ms) are enough to ride out a busy moment */
    int32_t size = 4 * BLOCK;
    if (size < 2 * AAudioStream_getFramesPerBurst(s)) size = 2 * AAudioStream_getFramesPerBurst(s);
    (void)AAudioStream_setBufferSizeInFrames(s, size);
    if (AAudioStream_requestStart(s) != AAUDIO_OK) { (void)AAudioStream_close(s); return NULL; }
    return s;
}
static void nap_ms(long ms) { const struct timespec t = {0, ms * 1000000L}; nanosleep(&t, NULL); }
static void *output(void *none) {
    (void)none;
    AAudioStream *s = stream_open();
    lock();
    S.ready = s ? 1 : -1;
    unlock();
    if (!s) return NULL;
    int16_t out[BLOCK * 2];
    for (;;) {
        if (atomic_load(&app_paused)) {
            if (s) { (void)AAudioStream_close(s); s = NULL; }
            nap_ms(20);
            continue;
        }
        if (!s && !(s = stream_open())) { nap_ms(100); continue; }
        lock();
        mix(out, BLOCK);
        unlock();
        for (int at = 0; at < BLOCK;) {
            const aaudio_result_t k = AAudioStream_write(s, out + at * 2, BLOCK - at, 200000000);
            if (k < 0) { (void)AAudioStream_close(s); s = NULL; break; }   /* headphones plugged in or out: a new stream */
            if (k == 0 && atomic_load(&app_paused)) break;
            at += k;
        }
    }
}
static int output_start(void) {
    pthread_t t;
    if (pthread_create(&t, NULL, output, NULL) != 0) return 0;
    pthread_detach(t);
    return 1;
}
static void nap(void) { nap_ms(1); }
#elif SND_THREAD
typedef int (*PcmOpen)(void **, const char *, int, int);
typedef int (*PcmParams)(void *, int, int, unsigned, unsigned, int, unsigned);
typedef long (*PcmWrite)(void *, const void *, unsigned long);
typedef int (*PcmRecover)(void *, int, int);
typedef int (*PcmQuiet)(void *);
static void no_words(const char *file, int line, const char *fn, int err, const char *fmt, ...) { (void)file; (void)line; (void)fn; (void)err; (void)fmt; }
static void *output(void *none) {
    (void)none;
    void *lib = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL), *pcm = NULL;
    PcmOpen open = NULL;
    PcmParams params = NULL;
    PcmWrite put = NULL;
    PcmRecover recover = NULL;
    PcmQuiet quiet = NULL;
    if (lib) {
        void *f[5];
        static const char *const name[5] = {"snd_pcm_open", "snd_pcm_set_params", "snd_pcm_writei", "snd_pcm_recover", "snd_lib_error_set_handler"};
        for (int i = 0; i < 5; i++) f[i] = dlsym(lib, name[i]);
        memcpy(&open, &f[0], sizeof open);
        memcpy(&params, &f[1], sizeof params);
        memcpy(&put, &f[2], sizeof put);
        memcpy(&recover, &f[3], sizeof recover);
        memcpy(&quiet, &f[4], sizeof quiet);
    }
    if (quiet) { void (*f)(const char *, int, const char *, int, const char *, ...) = no_words; void *p; memcpy(&p, &f, sizeof p); (void)quiet(p); }
    const int ok = open && params && put && recover && open(&pcm, "default", 0, 0) >= 0 && params(pcm, 2, 3, 2, RATE, 1, 60000) >= 0;
    lock();
    S.ready = ok ? 1 : -1;
    unlock();
    if (!ok) return NULL;
    int16_t out[BLOCK * 2];
    for (;;) {
        lock();
        mix(out, BLOCK);
        unlock();
        for (int at = 0; at < BLOCK;) {
            long k = put(pcm, out + at * 2, (unsigned long)(BLOCK - at));
            if (k < 0) k = recover(pcm, (int)k, 1);
            if (k < 0) { lock(); S.ready = -1; unlock(); return NULL; }
            at += (int)k;
        }
    }
}
static int output_start(void) {
    pthread_t t;
    if (pthread_create(&t, NULL, output, NULL) != 0) return 0;
    pthread_detach(t);
    return 1;
}
static void nap(void) { const struct timespec t = {0, 1000000}; nanosleep(&t, NULL); }
#endif
static int f_device(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    (void)argv;
    int ok = 0;
#if SND_THREAD
    if (!(vm->caps & CAP_WINDOW)) return vm_set_error(vm, E_PERM, "sound output is not permitted (run with --allow-window; never available with --deterministic)");
    if (!S.running) { S.running = 1; if (!output_start()) S.ready = -1; }
    for (;;) {
        lock();
        ok = S.ready;
        unlock();
        if (ok) break;
        nap();
    }
#else
    (void)vm;
#endif
    *ret = v_bool(ok > 0);
    return 0;
}

/* ---- the module ---- */
typedef struct { Dec *d; int buffer; } DecObj;
typedef struct { Src *s; } SrcObj;
static void decobj_release(void *self) { DecObj *o = self; lock(); dec_drop(o->d); unlock(); o->d = NULL; }
static void srcobj_release(void *self) { SrcObj *o = self; lock(); src_drop(o->s); unlock(); o->s = NULL; }
extern const NativeClass snd_dec_class, snd_src_class;
static int oom(VM *vm) { return vm_set_error(vm, E_MEMORY, "out of memory"); }
static int new_dec(VM *vm, Dec *d, int buffer, SpValue *ret) {
    SNativeObj *n = vm_new_native_obj(vm, &snd_dec_class, sizeof(DecObj));
    if (!n) { lock(); dec_drop(d); unlock(); return oom(vm); }
    *(DecObj *)n->data = (DecObj){d, buffer};
    *ret = v_obj(T_NATIVE, n);
    return 0;
}
static double num(SpValue v) { return v.type == T_INT ? (double)v.as.i : v.type == T_FLOAT ? v.as.f : 0; }
static int64_t whole(SpValue v) { const double d = num(v); return v.type == T_INT ? v.as.i : d > -9e15 && d < 9e15 ? (int64_t)d : 0; }
static int f_open(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const uint8_t *p = typed_u8_data(argv[0]);
    if (!p) return vm_set_error(vm, E_TYPE, "bytes must be a typed.u8");
    const size_t n = (size_t)typed_len(argv[0]);
    Blob *b = calloc(1, sizeof *b);
    uint8_t *m = malloc(n + 16);
    if (!b || !m) { free(b); free(m); return oom(vm); }
    memcpy(m, p, n);
    memset(m + n, 0, 16);
    *b = (Blob){m, n, 1};
    Dec *d = NULL;
    static const DKind order[4] = {D_MP3, D_VORBIS, D_WAV, D_FLAC};
    const int64_t kind = argc > 1 && argv[1].type == T_INT ? argv[1].as.i : -1;
    if (kind >= 0 && kind < 4) d = dec_try(b, (DKind)kind);
    else for (int i = 0; i < 4 && !d; i++) d = dec_try(b, order[i]);
    blob_drop(b);
    *ret = v_nil();
    return d ? new_dec(vm, d, argc > 2 ? (int)(whole(argv[2]) & 0x3fffffff) : 16384, ret) : 0;
}
static Dec *dec_of(SpValue v) { return v.type == T_NATIVE && AS_NATIVE(v)->cls == &snd_dec_class ? ((DecObj *)AS_NATIVE(v)->data)->d : NULL; }
static int d_info(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    const Dec *d = dec_of(argv[0]);
    SArray *a = vm_new_array(vm, 5);
    if (!a) return oom(vm);
    *ret = v_obj(T_ARRAY, a);
    const int64_t v[5] = {d->rate, d->ch, d->bits, d->kind == D_MP3 ? (int64_t)d->m->nframe * m3_len(d->d + d->m->frame[0]) : d->total, d->pos};
    for (int i = 0; i < 5; i++) if (array_push(vm, a, v_int(v[i]))) return 1;
    return 0;
}
static int d_decode(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    DecObj *o = (DecObj *)AS_NATIVE(argv[0])->data;
    uint8_t *b = malloc((size_t)o->buffer + 16);
    if (!b) return oom(vm);
    lock();
    const int n = dec_read(o->d, b, o->buffer);
    unlock();
    *ret = n > 0 ? typed_u8_from(vm, b, (size_t)n) : v_nil();
    free(b);
    return n > 0 && ret->type != T_NATIVE ? oom(vm) : 0;
}
static int d_seek(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)vm;
    (void)argc;
    Dec *d = dec_of(argv[0]);
    const double t = num(argv[1]);
    lock();
    const double f = t * d->rate;
    const int64_t to = f < 9e15 ? (int64_t)f : (int64_t)9e15;
    if (!(d->kind == D_VORBIS && to >= d->total && to > 0)) dec_seek(d, to);
    unlock();
    *ret = v_nil();
    return 0;
}
static Dec *dec_clone(const Dec *d) { return dec_try(d->blob, (DKind)d->kind); }
static int d_clone(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    const DecObj *o = (const DecObj *)AS_NATIVE(argv[0])->data;
    lock();
    Dec *d = dec_clone(o->d);
    unlock();
    return d ? new_dec(vm, d, o->buffer, ret) : oom(vm);
}
static int f_samples(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Dec *d = dec_of(argv[0]);
    if (!d) return vm_set_error(vm, E_TYPE, "expected a decoder");
    size_t cap = d->total > 0 && d->total < 1 << 26 ? (size_t)d->total * (size_t)(d->bits / 8 * d->ch) + 65536 : 1 << 20, n = 0;
    uint8_t *b = malloc(cap);
    lock();
    for (int k = 1; b && k > 0; n += (size_t)k) {
        if (cap - n < 65536) {
            cap *= 2;
            uint8_t *c = realloc(b, cap);
            if (!c) free(b);
            b = c;
            if (!b) break;
        }
        k = dec_read(d, b + n, 65536);
    }
    unlock();
    if (!b) return oom(vm);
    *ret = typed_u8_from(vm, b, n);
    free(b);
    return ret->type == T_NATIVE ? 0 : oom(vm);
}
static int new_src(VM *vm, Src *s, SpValue *ret) {
    SNativeObj *n = s ? vm_new_native_obj(vm, &snd_src_class, sizeof(SrcObj)) : NULL;
    if (!n) { lock(); src_drop(s); unlock(); return oom(vm); }
    ((SrcObj *)n->data)->s = s;
    *ret = v_obj(T_NATIVE, n);
    return 0;
}
static Src *src_new(int type, int rate, int bits, int ch, int nbuf) {
    Src *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->refs = 1; s->type = type; s->rate = rate; s->bits = bits; s->ch = ch; s->nbuf = s->unused = nbuf;
    s->pitch = s->vol = s->hi = s->ref = s->roll = 1;
    s->maxd = 3.4028235e38f;
    s->cone[0] = s->cone[1] = 360;
    s->cone[3] = 1;
    return s;
}
static Buf *buf_new(const uint8_t *p, size_t n, int bits, int ch) {
    Buf *b = malloc(sizeof *b + n);
    if (!b) return NULL;
    b->refs = 1;
    b->frames = (int)(n / (size_t)(bits / 8 * ch));
    b->bits = bits;
    b->ch = ch;
    memcpy(b->b, p, n);
    return b;
}
static int f_source(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    const int rate = (int)whole(argv[1]), bits = (int)whole(argv[2]), ch = (int)whole(argv[3]), nbuf = (int)whole(argv[4]);
    Dec *d = dec_of(argv[0]);
    if (d) {
        Src *s = src_new(S_STREAM, d->rate, d->bits, d->ch, 8);
        if (!s) return oom(vm);
        const int size = d->bits / 8 * d->ch, want = ((const DecObj *)AS_NATIVE(argv[0])->data)->buffer;
        s->decbuf = want < size ? size : want / size * size;
        lock();
        s->dec = d;
        d->refs++;
        unlock();
        return new_src(vm, s, ret);
    }
    if (rate < 1 || (bits != 8 && bits != 16) || ch < 1 || ch > 8) return vm_set_error(vm, E_VALUE, "bad sound format");
    if (argv[0].type == T_NIL) return new_src(vm, src_new(S_QUEUE, rate, bits, ch, nbuf < 1 ? 8 : nbuf > 64 ? 64 : nbuf), ret);
    const uint8_t *p = typed_u8_data(argv[0]);
    if (!p) return vm_set_error(vm, E_TYPE, "expected a typed.u8 or a decoder");
    Src *s = src_new(S_STATIC, rate, bits, ch, 0);
    if (!s) return oom(vm);
    s->whole = buf_new(p, (size_t)typed_len(argv[0]), bits, ch);
    if (!s->whole) { free(s); return oom(vm); }
    if (s->whole->frames == 0) { src_drop(s); return vm_set_error(vm, E_VALUE, "a sound without samples"); }
    return new_src(vm, s, ret);
}
static Src *src_of(SpValue v) { return ((SrcObj *)AS_NATIVE(v)->data)->s; }
#define SRC Src *s = src_of(argv[0]); (void)vm; (void)argc; *ret = v_nil(); lock()
static int s_play(VM *vm, int argc, SpValue *argv, SpValue *ret) { SRC; *ret = v_bool(src_play(s)); unlock(); return 0; }
static int s_pause(VM *vm, int argc, SpValue *argv, SpValue *ret) { SRC; if (s->valid && s->state == P_PLAYING) s->state = P_PAUSED; unlock(); return 0; }
static int s_stop(VM *vm, int argc, SpValue *argv, SpValue *ret) { SRC; src_end(s); unlock(); return 0; }
static int s_playing(VM *vm, int argc, SpValue *argv, SpValue *ret) { SRC; *ret = v_bool(s->valid && s->state == P_PLAYING); unlock(); return 0; }
static int s_valid(VM *vm, int argc, SpValue *argv, SpValue *ret) { SRC; *ret = v_bool(s->valid); unlock(); return 0; }
static int s_free(VM *vm, int argc, SpValue *argv, SpValue *ret) { SRC; *ret = v_int(s->type == S_STATIC ? 0 : s->unused); unlock(); return 0; }
static int s_loop(VM *vm, int argc, SpValue *argv, SpValue *ret) { SRC; s->loop = argv[1].type == T_BOOL && argv[1].as.b; unlock(); return 0; }
static int s_tell(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SRC;
    const int64_t n = (s->valid ? play_offset(s) : 0) + s->offset;
    *ret = argc > 1 && argv[1].type == T_BOOL && argv[1].as.b ? v_int(n) : v_float((double)n / s->rate);
    unlock();
    return 0;
}
static int s_length(VM *vm, int argc, SpValue *argv, SpValue *ret) {      /* bytes in the queue of one that is fed */
    SRC;
    *ret = v_int(s->type == S_STATIC ? s->whole->frames : s->type == S_QUEUE ? s->queued / (s->bits / 8 * s->ch) : -1);
    unlock();
    return 0;
}
static int s_seek(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SRC;
    const int samples = argc > 2 && argv[2].type == T_BOOL && argv[2].as.b;
    const double t = num(argv[1]), sec = samples ? t / s->rate : t, frames = samples ? t : t * s->rate;
    int64_t at = frames < 2e9 ? (int64_t)frames : 2000000000;
    const int was = s->valid && s->state == P_PLAYING;
    int bad = 0;
    if (s->type == S_STREAM) {
        src_end(s);
        const double f = sec * s->dec->rate;
        const int64_t to = f < 9e15 ? (int64_t)f : (int64_t)9e15;
        if (!(s->dec->kind == D_VORBIS && to >= s->dec->total && to > 0)) dec_seek(s->dec, to);
        if (was) { (void)src_play(s); bad = !(s->valid && s->state == P_PLAYING); }
    } else if (s->valid) {
        int64_t all = 0;
        for (int i = 0; i < s->nq; i++) all += s->q[i]->frames;
        bad = at >= all;
        if (!bad) queue_place(s, at);
        at = 0;
    } else if (s->type == S_QUEUE) {
        while (s->nwait > 0 && at >= s->wait[0]->frames) {
            at -= s->wait[0]->frames;
            s->queued -= (int64_t)s->wait[0]->frames * s->ch * (s->bits / 8);
            buf_drop(s->wait[0]);
            memmove(s->wait, s->wait + 1, (size_t)(s->nwait - 1) * sizeof *s->wait);
            s->nwait--;
            s->unused++;
        }
        if (s->nwait == 0) at = 0;
    }
    if (was && bad) {
        src_end(s);
        if (s->loop) (void)src_play(s);
    } else s->offset = at;
    unlock();
    return 0;
}
static int floats(SpValue v, float *out, int n) {
    if (!typed_is(v) || typed_kind(v) != TK_F64 || typed_len(v) < n) return 0;
    for (int i = 0; i < n; i++) { SpValue x = v_nil(); (void)typed_peek(v, v_int(i), &x); out[i] = (float)x.as.f; }
    return 1;
}
static int s_set(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    static const int count[] = {1, 1, 2, 3, 3, 3, 4, 1, 2, 1, 1};
    const int64_t k = whole(argv[1]);
    float v[4];
    if (k < 0 || k > V_AIR || !floats(argv[2], v, count[k])) return vm_set_error(vm, E_TYPE, "bad setting");
    SRC;
    switch (k) {
        case V_PITCH: s->pitch = v[0]; break;
        case V_VOLUME: s->vol = v[0]; break;
        case V_LIMITS: s->lo = v[0]; s->hi = v[1]; break;
        case V_POSITION: memcpy(s->pos, v, sizeof s->pos); break;
        case V_VELOCITY: memcpy(s->vel, v, sizeof s->vel); break;
        case V_DIRECTION: memcpy(s->dir, v, sizeof s->dir); break;
        case V_CONE: memcpy(s->cone, v, sizeof s->cone); break;
        case V_RELATIVE: s->relative = v[0] > 0; break;
        case V_DISTANCES: s->ref = v[0]; s->maxd = v[1]; break;
        case V_ROLLOFF: s->roll = v[0]; break;
        default: s->air = v[0]; break;
    }
    unlock();
    return 0;
}
static int s_queue(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const uint8_t *p = typed_u8_data(argv[1]);
    const int64_t from = whole(argv[2]), n = whole(argv[3]);
    if (!p || from < 0 || n < 0 || n > typed_len(argv[1]) - from) return vm_set_error(vm, E_VALUE, "Data region out of bounds.");
    SRC;
    int ok = n == 0;
    if (!ok && s->type == S_QUEUE && s->unused > 0) {
        Buf *b = buf_new(p + from, (size_t)n, s->bits, s->ch);
        if (!b) { unlock(); return oom(vm); }
        s->queued += n;
        if (s->valid) s->q[s->nq++] = b;
        else s->wait[s->nwait++] = b;
        s->unused--;
        ok = 1;
    }
    *ret = v_bool(ok);
    unlock();
    return 0;
}
static void send_set(Send *f, SpValue *a) { f->kind = (int)whole(a[0]); f->gain = (float)num(a[1]); f->low = (float)num(a[2]); f->high = (float)num(a[3]); }
static int s_filter(VM *vm, int argc, SpValue *argv, SpValue *ret) { SRC; send_set(&s->direct, argv + 1); unlock(); return 0; }
static int s_send(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    const int64_t k = whole(argv[1]), fx = whole(argv[2]);
    if (k < 0 || k >= SENDS || fx >= EFFECTS) return vm_set_error(vm, E_VALUE, "bad effect number");
    SRC;
    for (; s->nsend <= (int)k; s->nsend++) s->send[s->nsend].fx = -1;
    s->send[k].fx = (int)fx;
    send_set(&s->send[k], argv + 3);
    if (s->send[k].kind == 0) { s->send[k].kind = 1; s->send[k].gain = s->send[k].high = 1; }
    unlock();
    return 0;
}
static int s_clone(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    SRC;
    Src *c = malloc(sizeof *c);
    if (c) {
        *c = *s;
        c->refs = 1;
        c->valid = c->nq = c->cur = c->off = c->to_loop = c->nwait = 0;
        c->state = P_INITIAL;
        c->offset = c->queued = 0;
        c->unused = c->nbuf;
        if (c->whole) c->whole->refs++;
        if (c->dec) { c->dec = dec_clone(s->dec); if (!c->dec) { free(c); c = NULL; } }
    }
    unlock();
    return new_src(vm, c, ret);
}
static int f_listener(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    static const int count[] = {1, 3, 3, 6, 1, 1};
    const int64_t k = whole(argv[0]);
    float v[6];
    if (k < 0 || k > 5 || !floats(argv[1], v, count[k])) return vm_set_error(vm, E_TYPE, "bad setting");
    lock();
    switch (k) {
        case 0: S.vol = v[0]; break;
        case 1: memcpy(S.pos, v, sizeof S.pos); break;
        case 2: memcpy(S.vel, v, sizeof S.vel); break;
        case 3: memcpy(S.front, v, sizeof S.front); memcpy(S.up, v + 3, sizeof S.up); break;
        case 4: S.doppler = v[0]; break;
        default: S.model = (int)v[0]; break;
    }
    unlock();
    *ret = v_nil();
    return 0;
}
static int f_effect(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    const int64_t k = whole(argv[0]), kind = whole(argv[1]);
    float p[16];
    if (k < 0 || k >= EFFECTS || kind < 0 || kind > FX_EQUALIZER || !floats(argv[3], p, 16)) return vm_set_error(vm, E_VALUE, "bad effect");
    lock();
    if (!S.fx[k]) S.fx[k] = calloc(1, sizeof(Fx));
    const int ok = S.fx[k] && fx_set(S.fx[k], (int)kind, p, (float)num(argv[2]));
    unlock();
    *ret = v_nil();
    return ok ? 0 : oom(vm);
}
static int f_tick(VM *vm, int argc, SpValue *argv, SpValue *ret) {      /* no card: the program's clock moves the sources on */
    (void)argc;
    *ret = v_nil();
    const double t = num(argv[0]);
    int bad = 0;
    lock();
    if (S.ready <= 0 && t > 0) {
        S.owed += t * RATE;
        if (S.nvoice == 0 && !S.recording) S.owed -= floor(S.owed);
        while (S.owed >= 1) {
            const int n = S.owed > BLOCK ? BLOCK : (int)S.owed;
            S.owed -= n;
            if (!S.recording) { mix(NULL, n); if (S.nvoice == 0) S.owed -= floor(S.owed); continue; }
            if (S.nrec + (size_t)n > S.caprec) {
                const size_t cap = (S.nrec + (size_t)n) * 2;
                int16_t *r = realloc(S.rec, cap * 4);
                if (!r) { bad = 1; break; }
                S.rec = r;
                S.caprec = cap;
            }
            mix(S.rec + S.nrec * 2, n);
            S.nrec += (size_t)n;
        }
        update_all();
    }
    unlock();
    return bad ? oom(vm) : 0;
}
static int f_voices(VM *vm, int argc, SpValue *argv, SpValue *ret) { (void)vm; (void)argc; (void)argv; lock(); *ret = v_int(S.nvoice); unlock(); return 0; }
static int f_quiet(VM *vm, int argc, SpValue *argv, SpValue *ret) {     /* the program is over: nothing sounds, everything as at the start */
    (void)vm; (void)argc; (void)argv;
    lock();
    while (S.nvoice > 0) src_end(S.voice[0]);
    for (int i = 0; i < EFFECTS; i++) { if (S.fx[i]) free(S.fx[i]->line); free(S.fx[i]); S.fx[i] = NULL; }
    S.vol = S.doppler = 1;
    S.model = 2;
    memset(S.pos, 0, sizeof S.pos);
    memset(S.vel, 0, sizeof S.vel);
    S.front[0] = S.front[1] = S.up[0] = S.up[2] = 0;
    S.front[2] = -1;
    S.up[1] = 1;
    S.owed = 0;
    free(S.rec);
    S.rec = NULL;
    S.nrec = S.caprec = 0;
    S.recording = 0;
    unlock();
    *ret = v_nil();
    return 0;
}
static int f_record(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    lock();
    const int on = argv[0].type == T_BOOL && argv[0].as.b;
    *ret = S.rec && !on ? typed_u8_from(vm, (const unsigned char *)S.rec, S.nrec * 4) : v_nil();
    if (!on) S.nrec = 0;
    S.recording = on;
    unlock();
    return 0;
}
typedef struct { Theo *t; } VidObj;
static void vidobj_release(void *self) { VidObj *o = self; theo_drop(o->t); o->t = NULL; }
extern const NativeClass snd_vid_class;
static int f_video(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    const uint8_t *p = typed_u8_data(argv[0]);
    if (!p) return vm_set_error(vm, E_TYPE, "bytes must be a typed.u8");
    Theo *t = theo_open(p, (size_t)typed_len(argv[0]));
    *ret = v_nil();
    if (!t) return 0;
    SNativeObj *n = vm_new_native_obj(vm, &snd_vid_class, sizeof(VidObj));
    if (!n) { theo_drop(t); return oom(vm); }
    ((VidObj *)n->data)->t = t;
    *ret = v_obj(T_NATIVE, n);
    return 0;
}
static int v_info(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    const Theo *t = ((const VidObj *)AS_NATIVE(argv[0])->data)->t;
    const SpValue v[5] = {v_int(t->pw), v_int(t->ph), v_int(t->npack), v_int(t->fnum), v_int(t->fden)};
    SArray *a = vm_new_array(vm, 5);
    if (!a) return oom(vm);
    *ret = v_obj(T_ARRAY, a);
    for (int i = 0; i < 5; i++) if (array_push(vm, a, v[i])) return 1;
    return 0;
}
/* frame(k, canvas, smooth): paints it; plane(k, 0..2): the bytes of Y, Cb or Cr */
static int v_frame(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc; (void)ret;
    Theo *t = ((VidObj *)AS_NATIVE(argv[0])->data)->t;
    Canvas *c = canvas_peek(argv[2]);
    if (!c || c->w != t->pw || c->h != t->ph) return vm_set_error(vm, E_VALUE, "expected a canvas of %d x %d", t->pw, t->ph);
    const int64_t k = whole(argv[1]);
    theo_go(t, k < 0 ? 0 : k > t->npack ? t->npack : (int)k);
    if (!theo_paint(t, c->px, sp_truthy(argv[3]))) return oom(vm);
    return 0;
}
static int v_plane(VM *vm, int argc, SpValue *argv, SpValue *ret) {
    (void)argc;
    Theo *t = ((VidObj *)AS_NATIVE(argv[0])->data)->t;
    const int64_t k = whole(argv[1]), i = whole(argv[2]);
    if (i < 0 || i > 2) return vm_set_error(vm, E_INDEX, "no such plane");
    theo_go(t, k < 0 ? 0 : k > t->npack ? t->npack : (int)k);
    const TView v = theo_view(t, (int)i);
    *ret = typed_u8_new_nz(vm, (size_t)v.w * (size_t)v.h);
    if (ret->type != T_NATIVE) return oom(vm);
    uint8_t *to = typed_u8_data(*ret);
    for (int y = 0; y < v.h; y++) memcpy(to + (size_t)y * (size_t)v.w, v.top - (size_t)y * v.stride, (size_t)v.w);
    return 0;
}
static int f_cast(VM *vm, int argc, SpValue *argv, SpValue *ret) {      /* the same bytes as typed.i16 or typed.u8 */
    (void)argc;
    if (!typed_is(argv[0])) return vm_set_error(vm, E_TYPE, "expected a typed array");
    const int wide = argv[1].type == T_BOOL && argv[1].as.b, k = typed_kind(argv[0]);
    if (k != TK_U8 && k != TK_I16) return vm_set_error(vm, E_TYPE, "expected typed.u8 or typed.i16");
    const size_t n = (size_t)typed_len(argv[0]) * (k == TK_I16 ? 2 : 1);
    SpValue out = wide ? typed_new(vm, TK_I16, (int64_t)(n / 2)) : typed_u8_new_nz(vm, n);
    if (out.type != T_NATIVE) return oom(vm);
    memcpy((char *)AS_NATIVE(out)->data + TYPED_DATA_OFF, (const char *)AS_NATIVE(argv[0])->data + TYPED_DATA_OFF, wide ? n / 2 * 2 : n);
    *ret = out;
    return 0;
}
static const NativeDesc dec_methods[] = {{"info", 1, 1, d_info}, {"decode", 1, 1, d_decode}, {"seek", 2, 2, d_seek}, {"clone", 1, 1, d_clone}, {NULL, 0, 0, NULL}};
static const NativeDesc src_methods[] = {
    {"play", 1, 1, s_play}, {"pause", 1, 1, s_pause}, {"stop", 1, 1, s_stop}, {"playing", 1, 1, s_playing}, {"valid", 1, 1, s_valid}, {"free", 1, 1, s_free}, {"loop", 2, 2, s_loop},
    {"tell", 1, 2, s_tell}, {"length", 1, 1, s_length}, {"seek", 2, 3, s_seek}, {"set", 3, 3, s_set}, {"queue", 4, 4, s_queue}, {"filter", 5, 5, s_filter}, {"send", 7, 7, s_send},
    {"clone", 1, 1, s_clone}, {NULL, 0, 0, NULL}};
static const NativeDesc vid_methods[] = {{"info", 1, 1, v_info}, {"frame", 4, 4, v_frame}, {"plane", 3, 3, v_plane}, {NULL, 0, 0, NULL}};
const NativeClass snd_vid_class = {"video stream", vid_methods, vidobj_release, NULL};
const NativeClass snd_dec_class = {"sound decoder", dec_methods, decobj_release, NULL}, snd_src_class = {"sound source", src_methods, srcobj_release, NULL};
const NativeDesc lib_snd_fns[] = {
    {"open", 1, 3, f_open}, {"samples", 1, 1, f_samples}, {"source", 5, 5, f_source}, {"listener", 2, 2, f_listener}, {"effect", 4, 4, f_effect}, {"device", 0, 0, f_device},
    {"tick", 1, 1, f_tick}, {"cast", 2, 2, f_cast}, {"video", 1, 1, f_video}, {"voices", 0, 0, f_voices}, {"quiet", 0, 0, f_quiet}, {"record", 1, 1, f_record}, {NULL, 0, 0, NULL}};
