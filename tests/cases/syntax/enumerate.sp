for i, x in enumerate(["a", "b", "c"]):
    print(i, x)
for i, x in enumerate(["a", "b"], 1):
    print(i, x)
for i, k in enumerate({p: 1, q: 2}):
    print(i, k)
for i, r in enumerate(range(10, 13), 100):
    print(i, r)
for i, x in enumerate([]):
    print("none")
else:
    print("empty")
let total = 0
for i, x in enumerate([5, 6, 7]):
    total += i * x
print(total)
try:
    enumerate(5)
catch e:
    print(e.message)
let acc = 0
for i, x in enumerate(range(0, 5000)):
    acc += i - x
for i, x in enumerate([1, 2, 3]):
    acc += x
print(acc)
