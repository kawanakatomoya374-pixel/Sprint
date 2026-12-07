# index_of / contains / reverse over packed int, packed float, boxed and mixed arrays
let ints = [5, 3, 9, 3, 7]
let flts = [1.5, 2.0, 0.0, 2.5]
let strs = ["apple", "pear", "fig", "pear"]
let mixed = [1, "a", 2.0, nil, true, [1], 3]
print(ints.index_of(3), ints.index_of(7), ints.index_of(8), ints.index_of(3.0), ints.index_of("3"))
print(flts.index_of(2.0), flts.index_of(2), flts.index_of(-0.0), flts.index_of(9.5))
print(strs.index_of("pear"), strs.index_of("fig"), strs.index_of("fi" .. "g"), strs.index_of("kiwi"), strs.index_of(1))
print(mixed.index_of(2), mixed.index_of("a"), mixed.index_of(nil), mixed.index_of(true), mixed.index_of(3), mixed.index_of(1.0))
print([].index_of(1), [1].index_of(1), [].contains(1))
print(ints.contains(9), ints.contains(10), strs.contains("fig"), 3 in ints, "kiwi" in strs, 2 in flts)
let big = []
for i in range(2000):
    big.append(i * 3)
print(big.index_of(0), big.index_of(5997), big.index_of(5998), big.contains(300))
let fb = []
for i in range(300):
    fb.append(i * 0.5)
print(fb.index_of(149.5), fb.index_of(150), fb.index_of(1000.0))
for a in [[1, 2, 3, 4, 5], [1, 2, 3, 4], [1], [], [1.5, 2.5, 3.5], ["a", "b", "c"], [1, "x", 2.0, nil, true], [true, false, true]]:
    a.reverse()
    print(a)
let r = []
for i in range(1001):
    r.append(i)
r.reverse()
print(r[0], r[500], r[1000], len(r))
r.reverse()
print(r[0], r[1000])
