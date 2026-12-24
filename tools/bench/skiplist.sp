# skip list with arrays of forward links
class Node:
    let key = 0
    let next = []
    func init(self, key, level):
        self.key = key
        self.next = [nil for i in range(level)]
func run():
    let maxl = 10
    let head = Node(-1, maxl)
    let seed = 42
    let update = [head for i in range(maxl)]
    for i in range(20000):
        let key = (i * 7919) % 20011
        let n = head
        for l in range(maxl - 1, -1, -1):
            while n.next[l] != nil and n.next[l].key < key:
                n = n.next[l]
            update[l] = n
        let level = 1
        seed = (seed * 1103 + 377) % 65537
        let bits = seed
        while bits % 2 == 1 and level < maxl:
            level += 1
            bits = bits // 2
        let x = Node(key, level)
        for l in range(level):
            x.next[l] = update[l].next[l]
            update[l].next[l] = x
    let s = 0
    for i in range(60000):
        let key = (i * 31) % 20011
        let n = head
        for l in range(maxl - 1, -1, -1):
            while n.next[l] != nil and n.next[l].key < key:
                n = n.next[l]
        n = n.next[0]
        if n != nil and n.key == key:
            s += 1
    print(s)
run()
