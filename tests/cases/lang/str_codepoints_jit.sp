# for c in s.codepoints() in compiled loops: ASCII, multi-byte, empty, early exit, shared iterator
func total(s, n):
    let acc = 0
    for i in range(n):
        for c in s.codepoints():
            acc += c
    return acc
print(total("hello sprint world", 3000))
print(total("héllo wörld € 😀", 3000))
print(total("", 3000))
print(total("a", 3000))

func first_big(s, n):
    let found = 0
    for i in range(n):
        for c in s.codepoints():
            if c > 127:
                found += c
                break
    return found
print(first_big("abc€def", 3000))
print(first_big("abcdef", 3000))

func shared(s, n):
    let it = s.codepoints()
    let acc = 0
    for i in range(n):
        for c in it:
            acc += c
    return acc
print(shared("abc", 3000))

func two(s, n):
    let acc = 0
    for i in range(n):
        for a, b in s.codepoints():
            acc += a
    return acc
try:
    print(two("abc", 3000))
catch e:
    print("error", e)
