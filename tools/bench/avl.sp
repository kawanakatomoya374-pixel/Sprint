# AVL tree of class instances: insert, search
class Node:
    let key = 0
    let left = nil
    let right = nil
    let h = 1
    func init(self, key):
        self.key = key
func height(n):
    return n.h if n != nil else 0
func fix(n):
    let a = height(n.left)
    let b = height(n.right)
    n.h = (a if a > b else b) + 1
func rotr(y):
    let x = y.left
    y.left = x.right
    x.right = y
    fix(y)
    fix(x)
    return x
func rotl(x):
    let y = x.right
    x.right = y.left
    y.left = x
    fix(x)
    fix(y)
    return y
func insert(n, key):
    if n == nil:
        return Node(key)
    if key < n.key:
        n.left = insert(n.left, key)
    elif key > n.key:
        n.right = insert(n.right, key)
    else:
        return n
    fix(n)
    let b = height(n.left) - height(n.right)
    if b > 1:
        if key > n.left.key:
            n.left = rotl(n.left)
        return rotr(n)
    if b < -1:
        if key < n.right.key:
            n.right = rotr(n.right)
        return rotl(n)
    return n
func run():
    let s = 0
    for r in range(10):
        let root = nil
        for i in range(8000):
            root = insert(root, (i * 7919 + r) % 10007)
        for i in range(20000):
            let n = root
            let k = i % 10007
            while n != nil and n.key != k:
                n = n.left if k < n.key else n.right
            if n != nil:
                s += 1
        s += root.h
    print(s)
run()
