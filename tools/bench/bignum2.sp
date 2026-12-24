# big factorials with base-10000 limbs
func run():
    let total = 0
    for r in range(250):
        let a = [1]
        for k in range(2, 301):
            let carry = 0
            for i in range(len(a)):
                let v = a[i] * k + carry
                a[i] = v % 10000
                carry = v // 10000
            while carry > 0:
                a.append(carry % 10000)
                carry = carry // 10000
        for v in a:
            total += v
    print(total)
run()
