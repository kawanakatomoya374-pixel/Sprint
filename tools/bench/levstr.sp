# edit distance directly on strings, two rows
from math import min2
func dist(a, b):
    let m = len(b)
    let prev = [j for j in range(m + 1)]
    for i in range(1, len(a) + 1):
        let cur = [i]
        for j in range(1, m + 1):
            let c = prev[j - 1] if a[i - 1] == b[j - 1] else min2(prev[j - 1], min2(prev[j], cur[j - 1])) + 1
            cur.append(c)
        prev = cur
    return prev[m]
func run():
    let words = ["kitten", "sitting", "saturday", "sunday", "rosettacode", "raisethysword", "algorithm", "altruistic"]
    let s = 0
    for r in range(500):
        for a in words:
            for b in words:
                s += dist(a, b)
    print(s)
run()
