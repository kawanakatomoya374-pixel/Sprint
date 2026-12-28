def sieve(n):
    flags = []
    for i in range(n + 1):
        flags.append(True)
    count = 0
    i = 2
    while i <= n:
        if flags[i]:
            count += 1
            j = i * i
            while j <= n:
                flags[j] = False
                j += i
        i += 1
    return count
print(sieve(5000000))
