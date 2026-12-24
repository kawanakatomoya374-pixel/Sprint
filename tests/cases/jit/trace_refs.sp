class Node:
    let k = 0
    let left = nil
    let right = nil
    let name = ""
    func init(self, k):
        self.k = k
        self.left = nil
        self.right = nil
        self.name = "n"
func ins(root, k):
    let n = Node(k)
    if root == nil:
        return n
    let cur = root
    while true:
        if k < cur.k:
            if cur.left == nil:
                cur.left = n
                return root
            cur = cur.left
        else:
            if cur.right == nil:
                cur.right = n
                return root
            cur = cur.right
func lst(n):
    let head = nil
    for i in range(n):
        let x = Node(i)
        x.right = head
        head = x
    let s = 0
    while head != nil:
        s += head.k
        head = head.right
    return s
func names(ns):
    let c = 0
    for r in range(30):
        for i in range(len(ns)):
            let x = ns[i]
            if x.name == "n":
                x.name = "m"
            else:
                x.name = "n"
                c += 1
            if x.left == nil:
                c += 2
    return c
func tb(n):
    let t = {cur: nil, f: 1, s: "a"}
    let k = 0
    for i in range(n):
        if t.cur == nil:
            t.cur = [i]
            t.s = "b"
        else:
            k += t.cur[0]
            t.cur = nil
            t.s = "a"
        if t.s == "a":
            k += 1
    return [k, t.s, t.cur]
func up():
    let last = nil
    let cnt = 0
    func f(x):
        if last == nil or last != x:
            cnt += 1
        last = x
    for i in range(3000):
        f("ab" if i % 3 == 0 else "cd")
    return [cnt, last]
let root = nil
let x = 12345
for i in range(4000):
    x = (x * 1103515245 + 12345) % 2147483648
    root = ins(root, x)
let ns = [Node(i) for i in range(100)]
func depth(n):
    if n == nil:
        return 0
    let a = depth(n.left)
    let b = depth(n.right)
    return 1 + (a if a > b else b)
print(depth(root), lst(20000), names(ns), tb(4001), up())
let al = [nil, 1, nil, 2]
func q(n):
    let c = 0
    for i in range(n):
        if al[i % 4] == nil:
            c += 1
        else:
            c += al[i % 4]
    return c
print(q(4000))
