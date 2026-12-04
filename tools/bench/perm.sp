let cnt = 0
let a = [0, 1, 2, 3, 4, 5, 6, 7, 8]
func perm(k):
    if k == 9:
        if a[0] < a[8]:
            cnt += 1
        return 0
    for i in range(k, 9):
        let t = a[k]
        a[k] = a[i]
        a[i] = t
        perm(k + 1)
        t = a[k]
        a[k] = a[i]
        a[i] = t
    return 0
perm(0)
print(cnt)
