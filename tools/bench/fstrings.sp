# f-string formatting
func run():
    let total = 0
    for i in range(800000):
        let line = f"item {i}: qty={i % 9} name=n{i % 13}"
        total += len(line)
    print(total)
run()
