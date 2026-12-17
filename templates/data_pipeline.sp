# Data pipeline template: |> chains, destructuring with defaults, and match.
func parse_row(line):
    let [name, qty = "1", price = "0"] = line.split(",")
    return {name: name.trim(), qty: to_int(qty), price: to_float(price)}

func total(rows):
    let t = 0.0
    for {qty, price} in rows:
        t += qty * price
    return t

func describe(row):
    match row.qty:
        case 0:
            return row.name .. ": out of stock"
        case 1:
            return row.name .. ": single"
        case _:
            return row.name .. ": x" .. to_string(row.qty)

let rows = "apple,3,0.5\npear\nfig,0,2.0".split_lines().map(parse_row)
rows.map(describe).each(print)
print(total(rows))
print([1, 2, 3, 4] |> len)
let words = "b a c a b a".split(" ")
let counts = {}
for w in words:
    counts[w] = (counts[w] if has(counts, w) else 0) + 1
print(counts["a"], counts["b"], counts["c"])
