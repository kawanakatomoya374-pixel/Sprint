# a hot loop of allocating string methods must keep collecting (the heap limit is 256 MB; this allocates about 350 MB in total)
func main():
    let s = "hello world this is a long-ish line of text to be repeated"
    let acc = 0
    for i in range(150000):
        let u = s.repeat(40)
        acc += len(u)
        let w = u.slice(i % 7, i % 7 + 1000)
        acc += len(w.upper())
    return acc
print(main())
