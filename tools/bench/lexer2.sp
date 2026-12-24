# tokenizer producing token records
func run():
    let src = "let total = price * (qty + 12) - discount / 3.5 ; if total >= limit then print total end "
    let kw = {let: 1, if: 1, then: 1, print: 1, end: 1}
    let n = len(src)
    let sum = 0
    for r in range(20000):
        let toks = []
        let i = 0
        while i < n:
            let c = src[i]
            if c == 32:
                i += 1
            elif (c >= 97 and c <= 122) or c == 95:
                let j = i
                while j < n and src[j] >= 97 and src[j] <= 122:
                    j += 1
                let w = src.slice(i, j)
                toks.append({kind: "kw" if w in kw else "id", text: w})
                i = j
            elif c >= 48 and c <= 57:
                let j = i
                while j < n and ((src[j] >= 48 and src[j] <= 57) or src[j] == 46):
                    j += 1
                toks.append({kind: "num", text: src.slice(i, j)})
                i = j
            else:
                toks.append({kind: "op", text: src.slice(i, i + 1)})
                i += 1
        for t in toks:
            if t.kind == "kw":
                sum += len(t.text)
            elif t.kind == "id":
                sum += 2
            else:
                sum += 1
    print(sum)
run()
