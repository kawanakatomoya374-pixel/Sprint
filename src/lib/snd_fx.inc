/* the effects a source can be sent through (OpenAL's EFX set, by its documented parameters): part of lib_snd.c. All work on two channels at RATE. */
typedef struct { float b0, b1, b2, a1, a2, z[2][2]; } Biquad;
enum { SHELF_HIGH, SHELF_LOW, PEAK, PASS_LOW, PASS_HIGH, PASS_BAND };
static void biquad_set(Biquad *q, int kind, float hz, float gain, float width) {
    if (hz > RATE * 0.49f) hz = RATE * 0.49f;
    const double w = 2 * 3.14159265358979323846 * (double)hz / RATE, c = cos(w), s = sin(w), A = sqrt((double)(gain > 0.001f ? gain : 0.001f));
    const double al = width > 0 ? s * sinh(log(2.0) / 2 * (double)width * w / s) : s / 2 * sqrt(2.0), r = 2 * sqrt(A) * (s / 2 * sqrt(2.0));
    double b0, b1, b2, a0, a1, a2;
    switch (kind) {
        case SHELF_HIGH: b0 = A * (A + 1 + (A - 1) * c + r); b1 = -2 * A * (A - 1 + (A + 1) * c); b2 = A * (A + 1 + (A - 1) * c - r); a0 = A + 1 - (A - 1) * c + r; a1 = 2 * (A - 1 - (A + 1) * c); a2 = A + 1 - (A - 1) * c - r; break;
        case SHELF_LOW: b0 = A * (A + 1 - (A - 1) * c + r); b1 = 2 * A * (A - 1 - (A + 1) * c); b2 = A * (A + 1 - (A - 1) * c - r); a0 = A + 1 + (A - 1) * c + r; a1 = -2 * (A - 1 + (A + 1) * c); a2 = A + 1 + (A - 1) * c - r; break;
        case PEAK: b0 = 1 + al * A; b1 = -2 * c; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * c; a2 = 1 - al / A; break;
        case PASS_LOW: b0 = (1 - c) / 2; b1 = 1 - c; b2 = b0; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break;
        case PASS_HIGH: b0 = (1 + c) / 2; b1 = -1 - c; b2 = b0; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break;
        default: b0 = al; b1 = 0; b2 = -al; a0 = 1 + al; a1 = -2 * c; a2 = 1 - al; break;
    }
    q->b0 = (float)(b0 / a0); q->b1 = (float)(b1 / a0); q->b2 = (float)(b2 / a0); q->a1 = (float)(a1 / a0); q->a2 = (float)(a2 / a0);
}
static float biquad(Biquad *q, int c, float x) {
    const float y = q->b0 * x + q->z[c][0];
    q->z[c][0] = q->b1 * x - q->a1 * y + q->z[c][1];
    q->z[c][1] = q->b2 * x - q->a2 * y;
    return y;
}

enum { FX_NONE, FX_REVERB, FX_CHORUS, FX_DISTORTION, FX_ECHO, FX_FLANGER, FX_MODULATOR, FX_COMPRESSOR, FX_EQUALIZER };
#define LINE (1 << 15)      /* 0.74 s at 44100 Hz */
typedef struct { float b[LINE]; } Line;
typedef struct {
    int kind;
    float p[16], volume;
    Line *line;             /* the delay lines the kind needs */
    int nline, at, len[8];
    float phase, env, lp[8], fb[8];
    Biquad q[4];
    float in[3][BLOCK];     /* what the sources send in this block: left, right, everything from everywhere */
    int used;               /* blocks until it has faded away */
} Fx;
static int samples_of(float seconds, int top) { const float n = seconds * RATE; return n < 1 ? 1 : n > (float)top ? top : (int)n; }
static int fx_set(Fx *f, int kind, const float *p, float volume) {
    static const int lines[9] = {0, 8, 2, 0, 1, 2, 0, 0, 0};
    if (f->kind != kind) {
        free(f->line);
        f->line = lines[kind] ? calloc((size_t)lines[kind], sizeof *f->line) : NULL;
        if (lines[kind] && !f->line) { f->kind = FX_NONE; f->nline = 0; return 0; }
        f->nline = lines[kind];
        memset(f->lp, 0, sizeof f->lp);
        memset(f->fb, 0, sizeof f->fb);
        memset(f->q, 0, sizeof f->q);
        f->phase = f->env = 0;
        f->kind = kind;
    }
    memcpy(f->p, p, sizeof f->p);
    f->volume = volume;
    if (kind == FX_REVERB) {
        static const float t[8] = {0.0297f, 0.0371f, 0.0411f, 0.0437f, 0.0533f, 0.0617f, 0.0719f, 0.0797f};
        for (int i = 0; i < 8; i++) f->len[i] = samples_of(t[i] * (0.4f + 0.6f * p[2]), LINE - 1);
    } else if (kind == FX_DISTORTION) {
        biquad_set(&f->q[0], PASS_LOW, p[2], 1, 0);
        biquad_set(&f->q[1], PASS_BAND, p[3], 1, p[4] / p[3]);
    } else if (kind == FX_MODULATOR) biquad_set(&f->q[0], PASS_HIGH, p[2] > 1 ? p[2] : 1, 1, 0.75f);
    else if (kind == FX_EQUALIZER) {
        biquad_set(&f->q[0], SHELF_LOW, p[1], p[0], 0);
        biquad_set(&f->q[1], PEAK, p[3], p[2], p[4]);
        biquad_set(&f->q[2], PEAK, p[6], p[5], p[7]);
        biquad_set(&f->q[3], SHELF_HIGH, p[9], p[8], 0);
    }
    return 1;
}
static float wave_of(int wave, float ph) {      /* 0 sine, 1 triangle, 2 sawtooth, 3 square; ph in 0 .. 1 */
    if (wave == 0) return sinf(ph * 6.2831853f);
    if (wave == 1) return ph < 0.5f ? 4 * ph - 1 : 3 - 4 * ph;
    if (wave == 2) return 2 * ph - 1;
    return ph < 0.5f ? 1.0f : -1.0f;
}
static void fx_run(Fx *f, float *out, int n) {
    const float *p = f->p, vol = f->volume;
    int at = f->at;
    for (int i = 0; i < n; i++, at = (at + 1) & (LINE - 1)) {
        const float l = f->in[0][i], r = f->in[1][i], all = f->in[2][i];
        float ol = 0, or_ = 0;
        switch (f->kind) {
            case FX_REVERB: {
                /* gain highgain density diffusion decaytime decayhighratio earlygain earlydelay lategain latedelay */
                f->fb[0] += (all - f->fb[0]) * (0.2f + 0.8f * p[1]);      /* fb[0]: the high end taken off on the way in */
                f->line[7].b[at] = f->fb[0];
                const int early = samples_of(p[7], 13230), late = samples_of(p[7] + p[9], 17640);
                const float e0 = f->line[7].b[(at - early) & (LINE - 1)], e1 = f->line[7].b[(at - early - 353) & (LINE - 1)], e2 = f->line[7].b[(at - early - 811) & (LINE - 1)], e3 = f->line[7].b[(at - early - 1297) & (LINE - 1)];
                const float x = f->line[7].b[(at - late) & (LINE - 1)];
                float v[7], sum = 0;
                for (int k = 0; k < 7; k++) {
                    const float d = f->line[k].b[(at - f->len[k]) & (LINE - 1)], sec = (float)f->len[k] / RATE;
                    const float g = powf(0.001f, sec / p[4]), gh = powf(0.001f, sec / (p[4] * p[5])), damp = g > 0 ? gh / g : 0;
                    f->lp[k] += (d - f->lp[k]) * (damp > 1 ? 1 : damp < 0.02f ? 0.02f : damp);
                    v[k] = f->lp[k] * g;
                    sum += v[k];
                }
                for (int k = 0; k < 7; k++) f->line[k].b[at] = x * 0.4f + v[k] - sum * (2.0f / 7.0f) * (0.4f + 0.6f * p[3]);
                ol = (e0 + 0.7f * e2) * p[6] + (v[0] - v[2] + v[4] + v[6]) * p[8];
                or_ = (0.9f * e1 + 0.6f * e3) * p[6] + (v[1] - v[3] + v[5] - v[6]) * p[8];
                ol *= p[0] * 0.65f;
                or_ *= p[0] * 0.65f;
                break;
            }
            case FX_CHORUS: case FX_FLANGER: {
                /* waveform phase rate depth feedback delay */
                const float d = p[5] * RATE < 24 ? 24 : p[5] * RATE, sway = p[3] * d < d - 24 ? p[3] * d : d - 24;      /* never closer than 24 samples, as in OpenAL Soft */
                for (int c = 0; c < 2; c++) {
                    float ph = f->phase + (c ? p[1] / 360.0f : 0);
                    ph -= floorf(ph);
                    const float t = d + sway * wave_of(p[0] > 0.5f ? 1 : 0, ph);
                    const int k = (int)t;
                    const float fr = t - (float)k, *b = f->line[c].b, v = b[(at - k) & (LINE - 1)] * (1 - fr) + b[(at - k - 1) & (LINE - 1)] * fr;
                    f->line[c].b[at] = all + b[(at - (int)d) & (LINE - 1)] * p[4];
                    if (c) or_ = v; else ol = v;
                }
                f->phase += p[2] / RATE;
                if (f->phase >= 1) f->phase -= 1;
                break;
            }
            case FX_DISTORTION: {
                /* gain edge lowcut center bandwidth */
                const float e = sinf(p[1] * 1.5707963f), k = 2 * (e > 0.99f ? 0.99f : e) / (1 - (e > 0.99f ? 0.99f : e));
                for (int c = 0; c < 2; c++) {
                    float v = biquad(&f->q[0], c, c ? r : l);
                    v = (1 + k) * v / (1 + k * fabsf(v));
                    v = (1 + k) * v / (1 + k * fabsf(v)) * -1.0f;
                    v = (1 + k) * v / (1 + k * fabsf(v));
                    v = biquad(&f->q[1], c, v) * p[0];
                    if (c) or_ = v; else ol = v;
                }
                break;
            }
            case FX_ECHO: {
                /* delay tapdelay damping feedback spread */
                const int a = samples_of(p[0], 9130), b = a + samples_of(p[1], 17860);
                const float x = f->line[0].b[(at - a) & (LINE - 1)], y = f->line[0].b[(at - b) & (LINE - 1)], sp = p[4], gl = sqrtf(0.5f + 0.5f * fabsf(sp)), gs = sqrtf(0.5f - 0.5f * fabsf(sp));
                f->lp[0] += (y - f->lp[0]) * (1 - 0.9f * p[2]);
                f->line[0].b[at] = all + f->lp[0] * p[3];
                ol = sp < 0 ? x * gs + y * gl : x * gl + y * gs;
                or_ = sp < 0 ? x * gl + y * gs : x * gs + y * gl;
                break;
            }
            case FX_MODULATOR: {
                /* waveform frequency highcut */
                const float w = wave_of((int)p[0], f->phase);
                ol = biquad(&f->q[0], 0, l) * w;
                or_ = biquad(&f->q[0], 1, r) * w;
                f->phase += p[1] / RATE;
                f->phase -= floorf(f->phase);
                break;
            }
            case FX_COMPRESSOR: {
                const float a = p[0] > 0.5f ? (fabsf(l) > fabsf(r) ? fabsf(l) : fabsf(r)) : 1.0f, to = a < 0.5f ? 0.5f : a > 2.0f ? 2.0f : a;
                if (f->env < 0.5f) f->env = 1;
                f->env += (to - f->env) * (to > f->env ? 1 / (0.1f * RATE) : 1 / (0.2f * RATE));
                ol = l / f->env;
                or_ = r / f->env;
                break;
            }
            case FX_EQUALIZER:
                ol = l;
                or_ = r;
                for (int k = 0; k < 4; k++) { ol = biquad(&f->q[k], 0, ol); or_ = biquad(&f->q[k], 1, or_); }
                break;
            default: break;
        }
        out[2 * i] += ol * vol;
        out[2 * i + 1] += or_ * vol;
    }
    f->at = at;
}
