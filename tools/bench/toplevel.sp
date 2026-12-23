# a hot loop written directly at module level
let s = 0
let i = 0
while i < 5000000:
    if i % 3 == 0:
        s += i
    else:
        s -= 1
    i += 1
print(s)
