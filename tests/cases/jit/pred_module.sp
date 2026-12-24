# conditional updates of module variables and of a callee's own local, in a hot loop
let count = 0
let total = 0
let big = 0
let slots = [0, 0, 0, 0]
func tick(i):
    count += 1
    if i % 3 == 0:
        total += i
    if i > big:
        big = i
    slots[i & 3] += 1
func weigh(i):
    let w = 1
    if i & 7 == 5:
        w = 10
    if i % 5 == 0:
        w += 2
    return w
for i in range(300000):
    tick(i)
print(count, total, big, slots)
let s = 0
for i in range(300000):
    s += weigh(i)
print(s)
# a float into an int variable in the middle: the type changes once
let mixed = 0
func add(i):
    if i % 1000 == 999:
        mixed += 0.5 if i > 150000 else 1
for i in range(300000):
    add(i)
print(mixed)
