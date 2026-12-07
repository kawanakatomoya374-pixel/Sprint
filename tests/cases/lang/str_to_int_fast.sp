# to_int(string): the plain-decimal fast path and the general parser agree on every shape of input
let cases = ["12345", "-12345", "0", "-0", "007", "+5", "0x1f", "0b101", "0o17", "1_000", "123456789012345678", "1234567890123456789", "9223372036854775807", "9223372036854775808", "-9223372036854775808", "-9223372036854775809", "", "-", "+", "12a", "1__0", "_1", " 1"]
for c in cases:
    try:
        print(c, to_int(c))
    catch e:
        print(c, "error")
func hot(s, n):
    let acc = 0
    for i in range(n):
        acc += to_int(s)
    return acc
print(hot("12345", 5000))
print(hot("-77", 5000))
try:
    print(hot("12x", 5000))
catch e:
    print("error", e)
let t = {"a": 1, "b": 2}
func miss(t, k, n):
    let acc = 0
    for i in range(n):
        if t[k] == nil:
            acc += 1
    return acc
print(miss(t, "zz", 5000), miss(t, "a", 5000), miss(t, "b" .. "", 5000), miss(t, "a" .. "", 5000))
t["zz"] = 3
print(miss(t, "zz", 5000), miss(t, "z" .. "z", 5000))
