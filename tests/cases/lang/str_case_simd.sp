# upper() / lower(): every length around the 16-byte block, every ASCII letter boundary, non-ASCII bytes
let pieces = ["a", "z", "A", "Z", "@", "[", "`", "{", "0", " ", "é", "ü", "日", "m", "M", "~", "/", ":"]
let s = ""
let ok = true
let sums = [0, 0]
for n in range(70):
    let u = s.upper()
    let l = s.lower()
    if len(u) != len(s) or len(l) != len(s):
        ok = false
    for cp in u.codepoints():
        sums[0] += cp * (n + 1)
    for cp in l.codepoints():
        sums[1] += cp * (n + 1)
    s = s .. pieces[(n * 7 + n // 3) % len(pieces)]
print(ok, sums)
print("The Quick brown FOX jumps over the lazy dog 0123456789 éÉ日".upper())
print("The Quick brown FOX jumps over the lazy dog 0123456789 éÉ日".lower())
print("@[`{AZaz".upper(), "@[`{AZaz".lower())
print("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz".upper())
print("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz".lower())
print("already UPPER 123 ÀÉ".upper(), "already lower 123 àé".lower(), "".upper(), "x".upper(), "X".lower())
let big = "aB".repeat(40)
print(big.upper() == "AB".repeat(40), big.lower() == "ab".repeat(40))
