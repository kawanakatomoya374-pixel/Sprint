# inverted index: words to lists of documents
func run():
    let words = [f"w{i}" for i in range(300)]
    let s = 0
    for r in range(160):
        let index = {}
        for d in range(400):
            for k in range(12):
                let w = words[(d * 17 + k * 31 + r) % 300]
                if w not in index:
                    index[w] = []
                index[w].append(d)
        for w in words:
            if let l = index[w]:
                s += len(l) * l[0]
    print(s)
run()
