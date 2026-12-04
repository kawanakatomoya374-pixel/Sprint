let cap = 1024
let q = []
for i in range(cap):
    q.append(0)
let head = 0
let tail = 0
let cnt = 0
let s = 0
for i in range(3000000):
    if cnt < cap and i % 3 != 2:
        q[tail] = i
        tail = (tail + 1) % cap
        cnt += 1
    elif cnt > 0:
        s += q[head]
        head = (head + 1) % cap
        cnt -= 1
print(s, cnt)
