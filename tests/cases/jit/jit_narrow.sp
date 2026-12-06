# 32-bit rotate / mask idioms: the trace JIT turns them into ror and drops redundant masks, guarded on entry.
let M = 4294967295
func rotr(x, n):
    return ((x >> n) | (x << (32 - n))) & M

func mix(a, rounds):
    let e = a
    let f = 0x9e3779b9
    for i in range(rounds):
        let t = (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + f + i
        f = (rotr(f, 7) + e) & M
        e = (e + t) & M
    return e + f

# values stay below 2^32: the fast path
print(mix(12345, 1000))
print(mix(0, 1000))
# an entry value above 2^32 (or negative) must not be narrowed
print(mix(0x1ffffffff, 1000))
print(mix(-5, 1000))
print(mix(0xfffffffff, 1000))

# the mask itself changes between runs of the loop
func sumn(n, m):
    let s = 0
    for i in range(n):
        s = (s + i * 40503) & m
    return s
let mk = 4294967295
for r in range(4):
    print(sumn(5000, mk))
mk = 65535
print(sumn(5000, mk))
mk = 1048575
print(sumn(5000, mk))

# a mask kept in a module variable and a rotate whose operand is wider than 32 bits on the first trip only
let W = 255
func fold(xs):
    let h = 0
    for x in xs:
        h = (h * 31 + x) & W
    return h
let big = []
for i in range(300):
    big.append(i * 7919)
print(fold(big))
W = 1023
print(fold(big))
