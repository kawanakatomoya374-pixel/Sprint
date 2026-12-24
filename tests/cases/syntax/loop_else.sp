func find(xs, v):
    for x in xs:
        if x == v:
            print("found", x)
            break
    else:
        print("missing", v)
find([1, 2, 3], 2)
find([1, 2, 3], 9)
let i = 0
while i < 3:
    i += 1
else:
    print("while done", i)
let k = 0
while true:
    k += 1
    if k == 2:
        break
else:
    print("never")
print("k", k)
for a in range(2):
    for b in range(2):
        if b == 5:
            break
    else:
        print("inner else", a)
        continue
    print("not reached")
for z in []:
    print("no")
else:
    print("empty else")
