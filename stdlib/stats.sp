# stats: descriptive statistics over arrays of numbers. Functions never modify their arguments.
import math

export func sum(a):
    let s = 0
    for x in a:
        s += x
    return s

export func mean(a):
    if len(a) == 0:
        throw error("ValueError", "mean of an empty array")
    return sum(a) / len(a)

export func median(a):
    if len(a) == 0:
        throw error("ValueError", "median of an empty array")
    let s = a.copy()
    s.sort()
    let n = len(s)
    if n % 2 == 1:
        return s[n // 2]
    return (s[n // 2 - 1] + s[n // 2]) / 2

# population variance (ddof = 0) or sample variance (ddof = 1)
export func variance(a, ddof = 0):
    let n = len(a)
    if n - ddof <= 0:
        throw error("ValueError", "not enough data for variance")
    let m = mean(a)
    let s = 0.0
    for x in a:
        s += (x - m) * (x - m)
    return s / (n - ddof)

export func stdev(a, ddof = 0):
    return math.sqrt(variance(a, ddof))

# q in 0..100, linear interpolation between ranks
export func percentile(a, q):
    if len(a) == 0:
        throw error("ValueError", "percentile of an empty array")
    let s = a.copy()
    s.sort()
    let pos = (len(s) - 1) * q / 100.0
    let lo = to_int(math.floor(pos))
    let hi = lo + 1 if lo + 1 < len(s) else lo
    return s[lo] + (s[hi] - s[lo]) * (pos - lo)

export func mode(a):
    if len(a) == 0:
        throw error("ValueError", "mode of an empty array")
    let counts = {}
    let best = a[0]
    let bn = 0
    for x in a:
        counts[x] = (counts[x] if has(counts, x) else 0) + 1
        if counts[x] > bn:
            bn = counts[x]
            best = x
    return best

export func covariance(a, b, ddof = 0):
    if len(a) != len(b):
        throw error("ValueError", "arrays must have the same length")
    let ma = mean(a)
    let mb = mean(b)
    let s = 0.0
    for i in range(len(a)):
        s += (a[i] - ma) * (b[i] - mb)
    return s / (len(a) - ddof)

export func correlation(a, b):
    return covariance(a, b) / (stdev(a) * stdev(b))

export func zscores(a):
    let m = mean(a)
    let sd = stdev(a)
    return [(x - m) / sd for x in a]

export func cumsum(a):
    let out = []
    let s = 0
    for x in a:
        s += x
        out.append(s)
    return out

# [min, max]
export func minmax(a):
    let lo = a[0]
    let hi = a[0]
    for x in a:
        if x < lo:
            lo = x
        if x > hi:
            hi = x
    return [lo, hi]

# equal-width bins over [min, max]: array of counts
export func histogram(a, bins):
    let mm = minmax(a)
    let w = (mm[1] - mm[0]) / bins
    let out = [0 for i in range(bins)]
    for x in a:
        let i = bins - 1 if w == 0 else to_int((x - mm[0]) / w)
        if i >= bins:
            i = bins - 1
        out[i] += 1
    return out

# least-squares line y = slope * x + intercept: [slope, intercept]
export func linreg(xs, ys):
    let slope = covariance(xs, ys) / variance(xs)
    return [slope, mean(ys) - slope * mean(xs)]
