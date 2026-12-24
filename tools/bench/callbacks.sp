# event dispatch: lists of handlers by name
class Bus:
    let handlers = {}
    func init(self):
        self.handlers = {}
    func on(self, name, f):
        if self.handlers[name] == nil:
            self.handlers[name] = []
        self.handlers[name].append(f)
    func emit(self, name, v):
        let hs = self.handlers[name]
        if hs != nil:
            for h in hs:
                h(v)
func run():
    let b = Bus()
    let st = {a: 0, b: 0, c: 0}
    func onmove(v):
        st.a += v
    func onclick(v):
        st.b += 1
    func onkey(v):
        st.c += v * 2
    b.on("move", onmove)
    b.on("move", onclick)
    b.on("key", onkey)
    let names = ["move", "key", "none"]
    for i in range(1000000):
        b.emit(names[i % 3], i % 5)
    print(st.a, st.b, st.c)
run()
