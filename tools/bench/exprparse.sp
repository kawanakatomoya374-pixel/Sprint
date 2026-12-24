# recursive descent parser and evaluator over a string
class Parser:
    let s = ""
    let p = 0
    func init(self, s):
        self.s = s
    func expr(self):
        let v = self.term()
        while self.p < len(self.s):
            let c = self.s[self.p]
            if c == 43:
                self.p += 1
                v += self.term()
            elif c == 45:
                self.p += 1
                v -= self.term()
            else:
                break
        return v
    func term(self):
        let v = self.factor()
        while self.p < len(self.s) and self.s[self.p] == 42:
            self.p += 1
            v = v * self.factor() % 1000003
        return v
    func factor(self):
        if self.s[self.p] == 40:
            self.p += 1
            let v = self.expr()
            self.p += 1
            return v
        let v = 0
        while self.p < len(self.s) and self.s[self.p] >= 48 and self.s[self.p] <= 57:
            v = v * 10 + self.s[self.p] - 48
            self.p += 1
        return v
func run():
    let src = "(12+34)*5-(6*(7+8)-9)*3+128*(4-2)*(3+(1+2)*3)"
    let s = 0
    for i in range(100000):
        s += Parser(src).expr()
    print(s)
run()
