# complex numbers as instances with operator hooks
class C:
    let re = 0.0
    let im = 0.0
    func init(self, re, im):
        self.re = re
        self.im = im
    func __add(self, o):
        return C(self.re + o.re, self.im + o.im)
    func __mul(self, o):
        return C(self.re * o.re - self.im * o.im, self.re * o.im + self.im * o.re)
    func norm(self):
        return self.re * self.re + self.im * self.im
func run():
    let total = 0
    for y in range(800):
        for x in range(100):
            let c = C(x / 40.0 - 2.0, y / 400.0 - 1.0)
            let z = C(0.0, 0.0)
            let n = 0
            while n < 50 and z.norm() <= 4.0:
                z = z * z + c
                n += 1
            total += n
    print(total)
run()
