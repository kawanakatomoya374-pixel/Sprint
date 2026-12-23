# array append / pop churn and indexing from the end
func run():
    let st = []
    let s = 0
    for i in range(3000000):
        st.append(i % 100)
        if len(st) > 20:
            s += st[len(st) - 1] + st[len(st) - 10]
            while len(st) > 5:
                s += st.pop()
    print(s)
run()
