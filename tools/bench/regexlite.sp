# backtracking matcher for . and * (Pike's)
func matchhere(re, i, s, j):
    if i == len(re):
        return true
    if i + 1 < len(re) and re[i + 1] == 42:
        return matchstar(re[i], re, i + 2, s, j)
    if j < len(s) and (re[i] == 46 or re[i] == s[j]):
        return matchhere(re, i + 1, s, j + 1)
    return false
func matchstar(c, re, i, s, j):
    while true:
        if matchhere(re, i, s, j):
            return true
        if j < len(s) and (s[j] == c or c == 46):
            j += 1
        else:
            return false
func search(re, s):
    for j in range(len(s) + 1):
        if matchhere(re, 0, s, j):
            return j
    return -1
func run():
    let words = ["the quick brown fox", "jumps over the lazy dog", "aaaaaaaaab", "hello world"]
    let res = ["o.*o", "a*b", "z.*g", "wor", "qu.ck", "x$"]
    let s = 0
    for r in range(15000):
        for re in res:
            for w in words:
                s += search(re, w)
    print(s)
run()
