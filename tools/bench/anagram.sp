# group words by their letter counts
func run():
    let letters = ["a", "e", "r", "s", "t"]
    let seed = 29
    let groups = {}
    for w in range(600000):
        let count = [0, 0, 0, 0, 0]
        for i in range(5):
            seed = (seed * 16807) % 2147483647
            count[seed % 5] += 1
        let key = ""
        for i in range(5):
            key = key .. letters[i] .. count[i]
        groups[key] = (groups[key] ?? 0) + 1
    let biggest = 0
    for k, v in groups:
        if v > biggest:
            biggest = v
    print(len(groups), biggest)
run()
