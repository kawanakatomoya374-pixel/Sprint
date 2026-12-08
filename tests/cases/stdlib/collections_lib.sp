import collections

let a = collections.Set([1, 2, 3])
let b = collections.Set([2, 3, 4])
print(a.union(b).size(), a.intersect(b).to_array(), a.difference(b).to_array(), a.has(1), a.is_subset(a.union(b)))

let q = collections.PriorityQueue()
for x in [5, 1, 4, 2, 3]:
    q.push(x)
let out = []
while q.size() > 0:
    out.append(q.pop())
print(out)
let q2 = collections.PriorityQueue((p) => p[1])
q2.push(["b", 2])
q2.push(["a", 1])
print(q2.pop()[0], q2.peek()[0])

let bits = collections.BitArray(70)
bits.set(0)
bits.set(33)
bits.set(69)
bits.clear(0)
print(bits.get(0), bits.get(33), bits.get(69), bits.count())

let c = collections.LRUCache(2)
c.put("a", 1)
c.put("b", 2)
c.get("a")
c.put("c", 3)
print(c.get("b"), c.get("a"), c.get("c"), c.keys(), c.size())
try:
    collections.PriorityQueue().pop()
catch e:
    print(e.kind)
try:
    bits.get(70)
catch e:
    print(e.kind)
