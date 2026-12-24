# build formatted log lines and join them
func run():
    let levels = ["info", "warn", "error"]
    let total = 0
    for rep in range(60):
        let lines = []
        for i in range(20000):
            lines.append(f"[{levels[i % 3]}] request {i} took {i % 250} ms")
        let text = lines.join("\n")
        total += len(text)
    print(total)
run()
