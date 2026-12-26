# `x % c` compared with 0 at the ends of the range, for many c
func f0(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 3 == 0:
            s += 1
        x += 1
        if x % 3 != 0:
            t += i
    return [s, t]
func f1(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 5 == 0:
            s += 1
        x += 1
        if x % 5 != 0:
            t += i
    return [s, t]
func f2(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 6 == 0:
            s += 1
        x += 1
        if x % 6 != 0:
            t += i
    return [s, t]
func f3(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 7 == 0:
            s += 1
        x += 1
        if x % 7 != 0:
            t += i
    return [s, t]
func f4(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 9 == 0:
            s += 1
        x += 1
        if x % 9 != 0:
            t += i
    return [s, t]
func f5(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 10 == 0:
            s += 1
        x += 1
        if x % 10 != 0:
            t += i
    return [s, t]
func f6(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 12 == 0:
            s += 1
        x += 1
        if x % 12 != 0:
            t += i
    return [s, t]
func f7(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 14 == 0:
            s += 1
        x += 1
        if x % 14 != 0:
            t += i
    return [s, t]
func f8(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 15 == 0:
            s += 1
        x += 1
        if x % 15 != 0:
            t += i
    return [s, t]
func f9(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 18 == 0:
            s += 1
        x += 1
        if x % 18 != 0:
            t += i
    return [s, t]
func f10(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 20 == 0:
            s += 1
        x += 1
        if x % 20 != 0:
            t += i
    return [s, t]
func f11(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 24 == 0:
            s += 1
        x += 1
        if x % 24 != 0:
            t += i
    return [s, t]
func f12(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 25 == 0:
            s += 1
        x += 1
        if x % 25 != 0:
            t += i
    return [s, t]
func f13(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 28 == 0:
            s += 1
        x += 1
        if x % 28 != 0:
            t += i
    return [s, t]
func f14(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 31 == 0:
            s += 1
        x += 1
        if x % 31 != 0:
            t += i
    return [s, t]
func f15(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 48 == 0:
            s += 1
        x += 1
        if x % 48 != 0:
            t += i
    return [s, t]
func f16(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 60 == 0:
            s += 1
        x += 1
        if x % 60 != 0:
            t += i
    return [s, t]
func f17(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 96 == 0:
            s += 1
        x += 1
        if x % 96 != 0:
            t += i
    return [s, t]
func f18(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 100 == 0:
            s += 1
        x += 1
        if x % 100 != 0:
            t += i
    return [s, t]
func f19(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 127 == 0:
            s += 1
        x += 1
        if x % 127 != 0:
            t += i
    return [s, t]
func f20(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 255 == 0:
            s += 1
        x += 1
        if x % 255 != 0:
            t += i
    return [s, t]
func f21(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 360 == 0:
            s += 1
        x += 1
        if x % 360 != 0:
            t += i
    return [s, t]
func f22(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 1000 == 0:
            s += 1
        x += 1
        if x % 1000 != 0:
            t += i
    return [s, t]
func f23(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 1536 == 0:
            s += 1
        x += 1
        if x % 1536 != 0:
            t += i
    return [s, t]
func f24(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 4095 == 0:
            s += 1
        x += 1
        if x % 4095 != 0:
            t += i
    return [s, t]
func f25(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 65537 == 0:
            s += 1
        x += 1
        if x % 65537 != 0:
            t += i
    return [s, t]
func f26(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 1000000007 == 0:
            s += 1
        x += 1
        if x % 1000000007 != 0:
            t += i
    return [s, t]
func f27(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 2147483646 == 0:
            s += 1
        x += 1
        if x % 2147483646 != 0:
            t += i
    return [s, t]
func f28(a, n):
    let s = 0
    let t = 0
    let x = a
    for i in range(n):
        if x % 2147483644 == 0:
            s += 1
        x += 1
        if x % 2147483644 != 0:
            t += i
    return [s, t]
for a in [-9223372036854775807,9223372036854775000,-150,0,-3000000100,2147483000,-1000,123456789012345678]:
    print(0, f0(a, 700))
    print(1, f1(a, 700))
    print(2, f2(a, 700))
    print(3, f3(a, 700))
    print(4, f4(a, 700))
    print(5, f5(a, 700))
    print(6, f6(a, 700))
    print(7, f7(a, 700))
    print(8, f8(a, 700))
    print(9, f9(a, 700))
    print(10, f10(a, 700))
    print(11, f11(a, 700))
    print(12, f12(a, 700))
    print(13, f13(a, 700))
    print(14, f14(a, 700))
    print(15, f15(a, 700))
    print(16, f16(a, 700))
    print(17, f17(a, 700))
    print(18, f18(a, 700))
    print(19, f19(a, 700))
    print(20, f20(a, 700))
    print(21, f21(a, 700))
    print(22, f22(a, 700))
    print(23, f23(a, 700))
    print(24, f24(a, 700))
    print(25, f25(a, 700))
    print(26, f26(a, 700))
    print(27, f27(a, 700))
    print(28, f28(a, 700))
for k in range(3):
    print(0, f0(0 - 3 * k, 700), f0(9223372036854775806 - 900, 301), f0(-9223372036854775806, 300))
    print(1, f1(0 - 5 * k, 700), f1(9223372036854775805 - 900, 301), f1(-9223372036854775805, 300))
    print(2, f2(0 - 6 * k, 700), f2(9223372036854775806 - 900, 301), f2(-9223372036854775806, 300))
    print(3, f3(0 - 7 * k, 700), f3(9223372036854775807 - 900, 301), f3(-9223372036854775807, 300))
    print(4, f4(0 - 9 * k, 700), f4(9223372036854775800 - 900, 301), f4(-9223372036854775800, 300))
    print(5, f5(0 - 10 * k, 700), f5(9223372036854775800 - 900, 301), f5(-9223372036854775800, 300))
    print(6, f6(0 - 12 * k, 700), f6(9223372036854775800 - 900, 301), f6(-9223372036854775800, 300))
    print(7, f7(0 - 14 * k, 700), f7(9223372036854775800 - 900, 301), f7(-9223372036854775800, 300))
    print(8, f8(0 - 15 * k, 700), f8(9223372036854775800 - 900, 301), f8(-9223372036854775800, 300))
    print(9, f9(0 - 18 * k, 700), f9(9223372036854775800 - 900, 301), f9(-9223372036854775800, 300))
    print(10, f10(0 - 20 * k, 700), f10(9223372036854775800 - 900, 301), f10(-9223372036854775800, 300))
    print(11, f11(0 - 24 * k, 700), f11(9223372036854775800 - 900, 301), f11(-9223372036854775800, 300))
    print(12, f12(0 - 25 * k, 700), f12(9223372036854775800 - 900, 301), f12(-9223372036854775800, 300))
    print(13, f13(0 - 28 * k, 700), f13(9223372036854775800 - 900, 301), f13(-9223372036854775800, 300))
    print(14, f14(0 - 31 * k, 700), f14(9223372036854775800 - 900, 301), f14(-9223372036854775800, 300))
    print(15, f15(0 - 48 * k, 700), f15(9223372036854775776 - 900, 301), f15(-9223372036854775776, 300))
    print(16, f16(0 - 60 * k, 700), f16(9223372036854775800 - 900, 301), f16(-9223372036854775800, 300))
    print(17, f17(0 - 96 * k, 700), f17(9223372036854775776 - 900, 301), f17(-9223372036854775776, 300))
    print(18, f18(0 - 100 * k, 700), f18(9223372036854775800 - 900, 301), f18(-9223372036854775800, 300))
    print(19, f19(0 - 127 * k, 700), f19(9223372036854775807 - 900, 301), f19(-9223372036854775807, 300))
    print(20, f20(0 - 255 * k, 700), f20(9223372036854775680 - 900, 301), f20(-9223372036854775680, 300))
    print(21, f21(0 - 360 * k, 700), f21(9223372036854775800 - 900, 301), f21(-9223372036854775800, 300))
    print(22, f22(0 - 1000 * k, 700), f22(9223372036854775000 - 900, 301), f22(-9223372036854775000, 300))
    print(23, f23(0 - 1536 * k, 700), f23(9223372036854775296 - 900, 301), f23(-9223372036854775296, 300))
    print(24, f24(0 - 4095 * k, 700), f24(9223372036854775800 - 900, 301), f24(-9223372036854775800, 300))
    print(25, f25(0 - 65537 * k, 700), f25(9223372036854743039 - 900, 301), f25(-9223372036854743039, 300))
    print(26, f26(0 - 1000000007 * k, 700), f26(9223372036563603804 - 900, 301), f26(-9223372036563603804, 300))
    print(27, f27(0 - 2147483646 * k, 700), f27(9223372036854775800 - 900, 301), f27(-9223372036854775800, 300))
    print(28, f28(0 - 2147483644 * k, 700), f28(9223372036854775776 - 900, 301), f28(-9223372036854775776, 300))

# loops without a condition whose paths part in the middle, over slots only one of them has
func parts(n):
    let s = 0
    let u = 0
    for i in range(n):
        let j = 0
        while true:
            j += 1
            if j % 3 == 0:
                continue
            if j % 5 == 0:
                u += j
                continue
            if j > 60:
                break
            s += j
    return [s, u]
print(parts(400))
# a function of any kind of value, compiled when its argument is a string
func ser(v, out):
    if type(v) == "int":
        out.append(to_string(v))
    elif type(v) == "string":
        out.append(v)
    else:
        for k, x in v:
            out.append(to_string(k))
            ser(x, out)
func build(d, seed):
    if d == 0:
        return seed
    return {"a": build(d - 1, seed + 1), "c": "x", "b": [seed, build(d - 1, seed + 2)]}
let out = []
ser(build(8, 1), out)
print(len(out), len(out.join("")))
# match over strings, more ways than a chain of traces is good for
func cmd(n):
    let c = ["push", "add", "dup", "mul", "drop", "nop"]
    let a = 1
    let b = 2
    for i in range(n):
        match c[i % 6]:
            case "push":
                a = i % 100
            case "add":
                a = (a + b) % 1007
            case "dup":
                b = a
            case "mul":
                a = (a * b + 1) % 1007
            case "drop":
                a = b
            case _:
                b += 1
    return [a, b]
print(cmd(60000))
