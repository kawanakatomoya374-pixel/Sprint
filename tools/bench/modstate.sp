# module-level variables changed by functions
let count = 0
let total = 0
let table1 = [0, 0, 0, 0]
func tick(i):
    count += 1
    if i % 3 == 0:
        total += i
    table1[i & 3] += 1
for i in range(8000000):
    tick(i)
print(count, total, table1[2])
