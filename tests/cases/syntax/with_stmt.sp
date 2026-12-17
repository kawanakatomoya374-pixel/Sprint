# with NAME = expr: body   ==  let NAME = expr; defer NAME.close(); body   (in a block of its own)
class R:
    let n = ""
    func init(self, n):
        self.n = n
        print("open", n)
    func close(self):
        print("close", self.n)
func f():
    with a = R("a"):
        with b = R("b"):
            print("body", a.n, b.n)
        print("mid")
    print("after")
    with c = R("c"):
        return 5
print(f())
for i in [1, 2]:
    with r = R("loop" .. to_string(i)):
        if i == 1:
            continue
        print("two")
func g():
    with d = R("d"):
        throw error("ValueError", "boom")
try:
    g()
catch e:
    print("caught", e)
let with = 3
print(with)
print(1_000_000, 0b1010_0101, 0xFF_FF)
