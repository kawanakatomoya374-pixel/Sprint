# substring search: needles of every length near the vector width, at the start / end / overlapping, and from many start offsets
let hay = ""
let seed = 7
for i in range(300):
    seed = (seed * 16807) % 2147483647
    hay = hay .. "abcab"[seed % 4]
    if seed % 11 == 0:
        hay = hay .. "xyz"
let needles = ["a", "ab", "ba", "abc", "cab", "abca", "xyz", "zab", "abcabcab", "bcabcabcabcabcabcabcabcab", "xyzxyz", "q", "ca", "aaaa", "abcabcabcabcabcab"]
let total = 0
for r in range(40):
    for nd in needles:
        let p = hay.find(nd, 0)
        let c = 0
        while p >= 0:
            c += 1
            total += p
            p = hay.find(nd, p + 1)
        total += c * 1000
print(total)
print(hay.find("zzz", 0), hay.find("", 5), hay.find("a", len(hay) - 1), hay.find("b", len(hay)), hay.find("abc", 295))
print("hello world".find("world", 0), "hello world".find("d", 0), "hello world".find("hello world", 0), "hello world".find("hello world!", 0), "x".find("xy", 0))
