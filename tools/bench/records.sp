# array of records: update fields and aggregate
func run():
    let items = [{id: i, price: i % 97 + 1, qty: i % 5, total: 0} for i in range(2000)]
    let s = 0
    for r in range(1500):
        for it in items:
            it.total = it.price * it.qty + r
            if it.total > 100:
                s += it.total
            else:
                s += it.id % 3
    print(s)
run()
