# instances as table keys: visited sets
class Node:
    let id = 0
    let next = []
    func init(self, id):
        self.id = id
        self.next = []
func run():
    let nodes = [Node(i) for i in range(500)]
    for i in range(500):
        nodes[i].next.append(nodes[(i * 7 + 1) % 500])
        nodes[i].next.append(nodes[(i * 3 + 2) % 500])
    let s = 0
    for r in range(1500):
        let seen = {}
        let work = [nodes[r % 500]]
        seen[nodes[r % 500]] = true
        while len(work) > 0:
            let n = work.pop()
            s += n.id
            for m in n.next:
                if m not in seen:
                    seen[m] = true
                    work.append(m)
    print(s)
run()
