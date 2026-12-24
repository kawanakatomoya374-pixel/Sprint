# Runge-Kutta 4 with a derivative function returning an array
func deriv(x, y, z):
    return [10.0 * (y - x), x * (28.0 - z) - y, x * y - 8.0 / 3.0 * z]
func run():
    let x = 1.0
    let y = 1.0
    let z = 1.0
    let h = 0.005
    for i in range(1500000):
        let [a1, b1, c1] = deriv(x, y, z)
        let [a2, b2, c2] = deriv(x + a1 * h / 2, y + b1 * h / 2, z + c1 * h / 2)
        let [a3, b3, c3] = deriv(x + a2 * h / 2, y + b2 * h / 2, z + c2 * h / 2)
        let [a4, b4, c4] = deriv(x + a3 * h, y + b3 * h, z + c3 * h)
        x += h * (a1 + 2 * a2 + 2 * a3 + a4) / 6
        y += h * (b1 + 2 * b2 + 2 * b3 + b4) / 6
        z += h * (c1 + 2 * c2 + 2 * c3 + c4) / 6
    print(x > -30 and x < 30, y > -40 and y < 40, z > 0 and z < 60)
run()
