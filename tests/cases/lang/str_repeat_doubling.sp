for n in [0, 1, 2, 3, 5, 7, 8, 9, 15, 16, 17, 31, 33, 100]:
    for w in ["", "a", "ab", "abc", "日本", "xyz12"]:
        let r = w.repeat(n)
        let ok = len(r) == len(w) * n
        for k in range(n):
            if r.slice(k * len(w), (k + 1) * len(w)) != w:
                ok = false
        if not ok:
            print("BAD", n, w)
print("done", "ab".repeat(3), "-".repeat(5), "".repeat(9) == "", "abc".repeat(0) == "")
