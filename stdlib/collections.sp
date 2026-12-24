# collections: Set, PriorityQueue (binary min-heap), BitArray and LRUCache, written in Sprint.
import table

export class Set:
    let d = nil
    func init(self, items = nil):
        self.d = {}
        if items != nil:
            for x in items:
                self.d[x] = true
    func add(self, x):
        self.d[x] = true
    func remove(self, x):
        delete(self.d, x)
    func has(self, x):
        return has(self.d, x)
    func size(self):
        return len(self.d)
    func to_array(self):
        return table.keys(self.d)
    func union(self, o):
        let s = Set(self.to_array())
        for x in o.to_array():
            s.add(x)
        return s
    func intersect(self, o):
        let s = Set()
        for x in self.to_array():
            if o.has(x):
                s.add(x)
        return s
    func difference(self, o):
        let s = Set()
        for x in self.to_array():
            if not o.has(x):
                s.add(x)
        return s
    func is_subset(self, o):
        for x in self.to_array():
            if not o.has(x):
                return false
        return true

# min-heap ordered by the numbers (or by `key(item)` when a key function is given)
export class PriorityQueue:
    let h = nil
    let key = nil
    func init(self, key = nil):
        self.h = []
        self.key = key
    func k(self, i):
        let x = self.h[i]
        return x if self.key == nil else self.key(x)
    func size(self):
        return len(self.h)
    func push(self, x):
        self.h.append(x)
        let i = len(self.h) - 1
        while i > 0:
            let p = (i - 1) // 2
            if self.k(p) <= self.k(i):
                break
            let t = self.h[p]
            self.h[p] = self.h[i]
            self.h[i] = t
            i = p
    func peek(self):
        if len(self.h) == 0:
            throw error("IndexError", "peek from an empty queue")
        return self.h[0]
    func pop(self):
        let n = len(self.h)
        if n == 0:
            throw error("IndexError", "pop from an empty queue")
        let top = self.h[0]
        let last = self.h.pop()
        n -= 1
        if n > 0:
            self.h[0] = last
            let i = 0
            while true:
                let l = 2 * i + 1
                let r = l + 1
                let m = i
                if l < n and self.k(l) < self.k(m):
                    m = l
                if r < n and self.k(r) < self.k(m):
                    m = r
                if m == i:
                    break
                let t = self.h[m]
                self.h[m] = self.h[i]
                self.h[i] = t
                i = m
        return top

# fixed-size bit set backed by 32-bit words
export class BitArray:
    let n = 0
    let w = nil
    func init(self, n):
        self.n = n
        self.w = [0 for i in range((n + 31) // 32)]
    func check(self, i):
        if i < 0 or i >= self.n:
            throw error("IndexError", "bit index out of range")
    func set(self, i):
        self.check(i)
        self.w[i // 32] = self.w[i // 32] | (1 << (i % 32))
    func clear(self, i):
        self.check(i)
        self.w[i // 32] = self.w[i // 32] & ~(1 << (i % 32))
    func get(self, i):
        self.check(i)
        return (self.w[i // 32] >> (i % 32)) & 1 == 1
    func count(self):
        let c = 0
        for i in range(self.n):
            if self.get(i):
                c += 1
        return c

# least-recently-used cache holding at most `cap` entries
export class LRUCache:
    let cap = 0
    let d = nil
    let order = nil
    func init(self, cap):
        self.cap = cap
        self.d = {}
        self.order = []
    func touch(self, k):
        let i = self.order.index_of(k)
        if i >= 0:
            self.order.remove_at(i)
        self.order.append(k)
    func get(self, k, dflt = nil):
        if not has(self.d, k):
            return dflt
        self.touch(k)
        return self.d[k]
    func put(self, k, v):
        self.d[k] = v
        self.touch(k)
        if len(self.order) > self.cap:
            let old = self.order.remove_at(0)
            delete(self.d, old)
    func size(self):
        return len(self.d)
    func keys(self):
        return self.order.copy()
