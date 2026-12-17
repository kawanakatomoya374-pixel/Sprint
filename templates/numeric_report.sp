# Numeric template: descriptive statistics, a small linear solve and a spectrum.
import stats
import linalg
import fft
import math

let data = [2.0, 4.0, 4.0, 4.0, 5.0, 5.0, 7.0, 9.0]
print("mean", stats.mean(data), "sd", stats.stdev(data), "median", stats.median(data))
print("solve", linalg.solve([[2.0, 1.0], [1.0, 3.0]], [3.0, 5.0]))
let spec = fft.magnitudes(fft.fft(fft.from_real([0, 1, 0, -1, 0, 1, 0, -1])))
print([math.round(x * 100) / 100 for x in spec])
