let st = []
let seed = 1
let s = 0
for i in range(3000000):
    seed = (seed * 75 + 74) % 65537
    if seed % 3 != 0:
        st.append(seed)
    elif len(st) > 0:
        s += st.pop()
print(s, len(st))
