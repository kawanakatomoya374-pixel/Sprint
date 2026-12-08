# fft: radix-2 fast Fourier transform. A signal is an array of [re, im] pairs; length must be a power of two.
import math

export func from_real(a):
    return [[x * 1.0, 0.0] for x in a]

export func is_pow2(n):
    return n > 0 and (n & (n - 1)) == 0

func transform(x, sign):
    let n = len(x)
    if n == 1:
        return [[x[0][0], x[0][1]]]
    if not is_pow2(n):
        throw error("ValueError", "fft length must be a power of two")
    let ev = transform([x[i] for i in range(0, n, 2)], sign)
    let od = transform([x[i] for i in range(1, n, 2)], sign)
    let out = [nil for i in range(n)]
    for k in range(n // 2):
        let ang = sign * 2.0 * math.pi * k / n
        let c = math.cos(ang)
        let s = math.sin(ang)
        let tr = c * od[k][0] - s * od[k][1]
        let ti = c * od[k][1] + s * od[k][0]
        out[k] = [ev[k][0] + tr, ev[k][1] + ti]
        out[k + n // 2] = [ev[k][0] - tr, ev[k][1] - ti]
    return out

export func fft(x):
    return transform(x, -1.0)

export func ifft(x):
    let n = len(x)
    return [[p[0] / n, p[1] / n] for p in transform(x, 1.0)]

export func magnitudes(x):
    return [math.sqrt(p[0] * p[0] + p[1] * p[1]) for p in x]

# circular-free linear convolution of two real arrays (zero-padded to a power of two)
export func convolve(a, b):
    let need = len(a) + len(b) - 1
    let n = 1
    while n < need:
        n *= 2
    let pa = from_real(a)
    let pb = from_real(b)
    while len(pa) < n:
        pa.append([0.0, 0.0])
    while len(pb) < n:
        pb.append([0.0, 0.0])
    let fa = fft(pa)
    let fb = fft(pb)
    let prod = [[fa[i][0] * fb[i][0] - fa[i][1] * fb[i][1], fa[i][0] * fb[i][1] + fa[i][1] * fb[i][0]] for i in range(n)]
    return [p[0] for p in ifft(prod).slice(0, need)]
