# palindromic substrings by expanding around centres
func run():
    let parts = []
    let x = 7
    for i in range(2000):
        x = (x * 1103515245 + 12345) % 2147483648
        parts.append("a" if (x >> 16) % 2 == 0 else "b")
    let s = parts.join("")
    let n = len(s)
    let total = 0
    for r in range(1500):
        for c in range(2 * n - 1):
            let i = c // 2
            let j = i + c % 2
            while i >= 0 and j < n and s[i] == s[j]:
                total += 1
                i -= 1
                j += 1
    print(total)
run()
