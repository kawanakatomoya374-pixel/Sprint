# Algorithm skeleton: a pure function, its edge cases, and checks that document them.

# index of x in the sorted array a, or -1
func binary_search(a, x):
    let lo = 0
    let hi = len(a) - 1
    while lo <= hi:
        let mid = (lo + hi) // 2
        if a[mid] == x:
            return mid
        if a[mid] < x:
            lo = mid + 1
        else:
            hi = mid - 1
    return -1

let xs = [1, 3, 5, 7, 9, 11]
print(binary_search(xs, 7), binary_search(xs, 1), binary_search(xs, 11), binary_search(xs, 4), binary_search([], 1))
