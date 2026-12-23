# nested tables: counters two levels deep
func run():
    let stats = {}
    let names = ["ann", "bob", "cat", "dan"]
    let kinds = ["hit", "miss"]
    for n in names:
        stats[n] = {hit: 0, miss: 0}
    for i in range(1000000):
        let who = names[i % 4]
        let k = kinds[(i % 7) % 2]
        stats[who][k] += 1
    let s = 0
    for n in names:
        s = s * 31 + stats[n].hit - stats[n].miss
    print(s)
run()
