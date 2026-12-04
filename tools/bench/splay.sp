class Node:
    let key = 0
    let left = nil
    let right = nil
    func init(self, key):
        self.key = key
func insert(root, key):
    if root == nil:
        return Node(key)
    let cur = root
    while true:
        if key < cur.key:
            if cur.left == nil:
                cur.left = Node(key)
                break
            cur = cur.left
        elif key > cur.key:
            if cur.right == nil:
                cur.right = Node(key)
                break
            cur = cur.right
        else:
            break
    return root
func depth(n):
    if n == nil:
        return 0
    let a = depth(n.left)
    let b = depth(n.right)
    return 1 + (a if a > b else b)
let seed = 42
let root = nil
for i in range(300000):
    seed = (seed * 1664525 + 1013904223) & 4294967295
    root = insert(root, seed % 1000003)
print(depth(root))
