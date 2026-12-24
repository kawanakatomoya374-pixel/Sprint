import stats
import linalg
import fft
import math

func r(x):
    return math.round(x * 1000) / 1000

let d = [2, 4, 4, 4, 5, 5, 7, 9]
print(stats.mean(d), stats.median(d), stats.variance(d), stats.stdev(d), stats.mode(d))
print(stats.percentile(d, 50), stats.percentile(d, 90), stats.minmax(d), stats.cumsum([1, 2, 3]))
print(stats.histogram(d, 3), r(stats.correlation([1, 2, 3, 4], [2, 4, 6, 9])))
let lr = stats.linreg([1, 2, 3], [3, 5, 7])
print(r(lr[0]), r(lr[1]))

let m = [[2.0, 1.0], [1.0, 3.0]]
print(linalg.det(m), linalg.matmul(m, linalg.identity(2)), linalg.transpose([[1, 2, 3]]))
print([r(x) for x in linalg.solve(m, [3.0, 5.0])])
print([[r(x) for x in row] for row in linalg.inverse(m)])
print(linalg.dot([1, 2, 3], [4, 5, 6]), linalg.norm([3, 4]))

let sig = fft.fft(fft.from_real([1, 0, 0, 0]))
print(sig)
let back = fft.ifft(fft.fft(fft.from_real([1, 2, 3, 4])))
print([r(p[0]) for p in back])
print([r(x) for x in fft.convolve([1, 2, 3], [0, 1, 0.5])])

func fails(f):
    try:
        f()
    catch e:
        return e.kind
    return "no error"
print(fails(() => stats.mean([])), fails(() => linalg.solve([[1, 2], [2, 4]], [1, 2])), fails(() => fft.fft([[1, 0], [2, 0], [3, 0]])))
