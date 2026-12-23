# insert and look up words in a trie of nested arrays
func fill(n, v):
    let a = []
    a.reserve(n)
    for i in range(n):
        a.append(v)
    return a
func run():
    let seed = 9
    let next_ = fill(26, 0)
    let ends = [0]
    let nodes = 1
    let words = []
    for w in range(20000):
        let word = []
        seed = (seed * 16807) % 2147483647
        let n = 3 + seed % 6
        for i in range(n):
            seed = (seed * 16807) % 2147483647
            word.append(seed % 8)
        words.append(word)
    for word in words:
        let at = 0
        for c in word:
            let t = next_[at * 26 + c]
            if t == 0:
                t = nodes
                nodes += 1
                for j in range(26):
                    next_.append(0)
                ends.append(0)
                next_[at * 26 + c] = t
            at = t
        ends[at] += 1
    let found = 0
    for rep in range(120):
        for word in words:
            let at = 0
            for c in word:
                at = next_[at * 26 + c]
            found += ends[at]
    print(nodes, found)
run()
