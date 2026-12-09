func f(x):
    match x:
        case 1 | 2 | 3:
            return "small"
        case 10..19:
            return "teen"
        case -5..-1 | 100:
            return "neg-or-100"
        case "a".."f":
            return "letter"
        case [1 | 2, y]:
            return "arr" .. y
        case _:
            return "other"
for v in [1, 3, 15, -3, 100, "c", [2, 9], 50]:
    print(f(v))
