# membership tests with `in` on arrays and strings
func run():
    let primes = [2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47]
    let vowels = "aeiou"
    let letters = "abcdefghijklmnopqrstuvwxyz"
    let s = 0
    for i in range(2000000):
        if i % 50 in primes:
            s += 1
        let c = letters[i % 26:i % 26 + 1]
        if c in vowels:
            s += 2
    print(s)
run()
