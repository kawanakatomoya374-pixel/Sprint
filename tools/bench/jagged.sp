# jagged 3-level arrays: build and sum
func run():
    let s = 0
    for r in range(600):
        let cube = []
        for i in range(20):
            let plane = []
            for j in range(i + 1):
                plane.append([i * j + k for k in range(j + 1)])
            cube.append(plane)
        for plane in cube:
            for row in plane:
                for v in row:
                    s += v
    print(s)
run()
