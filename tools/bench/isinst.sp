# class tests with `is`
class Shape:
    let n = 0
class Circle extends Shape:
    let r = 2
class Square extends Shape:
    let w = 3
class Tri extends Shape:
    let b = 4
func run():
    let xs = [Circle(), Square(), Tri(), Shape(), Square()]
    let s = 0
    for i in range(3000000):
        let x = xs[i % 5]
        if x is Circle:
            s += x.r
        elif x is Square:
            s += x.w
        elif x is Tri:
            s += x.b
        elif x is Shape:
            s += 1
    print(s)
run()
