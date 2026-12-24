# subset sums by recursion with an accumulator
func count(a, i, left):
    if left == 0:
        return 1
    if i == len(a) or left < 0:
        return 0
    return count(a, i + 1, left - a[i]) + count(a, i + 1, left)
func run():
    let a = [3, 34, 4, 12, 5, 2, 7, 8, 9, 10, 15, 16, 23, 1, 6, 11, 13, 14]
    let s = 0
    for r in range(60):
        s += count(a, 0, 40 + r % 30)
    print(s)
run()
