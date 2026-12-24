# prefix and suffix tests
func run():
    let files = [f"file{i}.{'txt' if i % 3 == 0 else 'png'}" for i in range(300)]
    let s = 0
    for r in range(10000):
        for f in files:
            if f.ends_with(".txt"):
                s += 1
            if f.starts_with("file1"):
                s += 2
    print(s)
run()
