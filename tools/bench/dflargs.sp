# default and keyword arguments
func box(w, h=2, d=3):
    return w * h * d
func run():
    let s = 0
    for i in range(1000000):
        s += box(i % 10) + box(i % 7, 4) + box(i % 5, d=1)
    print(s)
run()
