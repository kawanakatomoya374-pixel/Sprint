import str
# the look-and-say sequence on byte arrays
func run():
    let s = [49]
    for gen in range(46):
        let t = []
        let i = 0
        let n = len(s)
        while i < n:
            let j = i + 1
            while j < n and s[j] == s[i]:
                j += 1
            t.append(48 + j - i)
            t.append(s[i])
            i = j
        s = t
    print(len(s))
run()
