func f(n):
    return n * 2
if (n := f(3)) > 5:
    print("big", n)
let items = [4, 5, 6]
let i = 0
while (v := items[i]) < 6:
    print(v)
    i += 1
print(v)
func g(xs):
    let total = 0
    for x in xs:
        if (sq := x * x) > 10:
            total += sq
    return total
print(g([1, 2, 3, 4, 5]))
let cnt = 0
cnt := cnt + 1
print(cnt, (cnt := 10) + 1, cnt)
let h = () => (z := 7) + 1
print(h())
