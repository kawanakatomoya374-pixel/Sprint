let parts = []
for i in range(60000):
    parts.append(to_string(i * 7 % 1000))
let text = parts.join(",")
let tot = 0
for r in range(8):
    let xs = text.split(",")
    for x in xs:
        tot += len(x)
print(tot, len(text))
