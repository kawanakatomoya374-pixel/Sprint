# composite string keys: a sparse grid keyed by "x,y"
func run():
    let grid = {}
    for y in range(120):
        for x in range(120):
            grid[f"{x},{y}"] = (x * y) % 7
    let s = 0
    for r in range(30):
        for y in range(1, 119):
            for x in range(1, 119):
                s += grid[f"{x - 1},{y}"] + grid[f"{x + 1},{y}"]
    print(s, len(grid))
run()
