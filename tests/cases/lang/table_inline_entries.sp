# small table literals keep their entries in the object block; growth, deletion and collection must still work
func mk(i):
    return {"a": i, "b": i + 1}
func churn(n):
    let keep = []
    let acc = 0
    for i in range(n):
        let t = mk(i)
        t["c"] = i * 2            # grows a 2-entry literal past its inline capacity
        if i % 50 == 0:
            keep.append(t)
        acc += t["a"] + t["b"] + t["c"]
        let u = {"x": i}
        u["x"] = nil               # delete from an inline table
        u["y"] = i
        acc += len(u)
    return [acc, len(keep), keep[3]["c"], keep[len(keep) - 1]["a"]]
print(churn(20000))
let big = {"p": 1, "q": 2, "r": 3, "s": 4}
for k in range(40):
    big["k" .. to_string(k)] = k
big["q"] = nil
print(len(big), big["p"], big["q"], big["k39"])
let t1 = {"a": 1}
let t2 = {"a": 1, "b": 2, "c": 3, "d": 4, "e": 5}
t1["b"] = 2
t1["c"] = 3
print(t1, t2)
