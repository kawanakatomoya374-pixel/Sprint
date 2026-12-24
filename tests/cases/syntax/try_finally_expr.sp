func risky(n):
    if n < 0:
        throw error("Neg", "neg")
    return n * 2

let a = try risky(4) else -1
let b = try risky(-4) else -1
let c = try risky(-4)
print(a, b, c)

func f(n):
    try:
        let v = risky(n)
        print("got", v)
        return v
    catch e:
        print("caught", e)
        return 0
    finally:
        print("cleanup", n)

print(f(3))
print(f(-3))

func g():
    try:
        return 1
    finally:
        print("g done")
print(g())

try:
    try:
        throw error("Inner", "inner")
    finally:
        print("fin1")
catch e:
    print("outer", e)

for i in [1, 2, 3]:
    try:
        if i == 2:
            continue
        print("i", i)
    finally:
        print("f", i)
