# a circular linked list of tables
func run():
    let s = 0
    for r in range(100):
        let first = {v: 0, next: nil}
        let last = first
        for i in range(1, 3000):
            let n = {v: i, next: nil}
            last.next = n
            last = n
        last.next = first
        let p = last
        let left = 3000
        while left > 1:
            for k in range(6 + r % 3):
                p = p.next
            p.next = p.next.next
            left -= 1
        s += p.v
    print(s)
run()
