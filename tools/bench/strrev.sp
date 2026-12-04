let src = "the quick brown fox jumps over the lazy dog"
let tot = 0
for r in range(20000):
    let out = ""
    for i in range(len(src)):
        out = src[i:i + 1] .. out
    tot += len(out) + (1 if out[0:3] == "god" else 0)
print(tot)
