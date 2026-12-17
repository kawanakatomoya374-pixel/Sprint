func inc(x):
    return x + 1
print(5 |> (v) => v + 1)
print(5 |> v => v * 2)
print(5 |> (v) => v * 2 |> inc |> (w) => w - 1)
5 |> v => v * 3 |> print
print((5 |> v => v + 1) * 2)
print([1, 2, 3] |> (xs) => xs.map((x) => x * 2) |> len)
print(7 |> (v) => "big" if v > 5 else "small")
print(4 |> (a, b = 10) => a + b)
let r = 3
    |> (v) => v * v
    |> (v) => v + 1
print(r)
print("hello" |> (s) => s .. "!" |> to_string)
