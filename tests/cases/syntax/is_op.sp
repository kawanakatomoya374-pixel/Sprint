class A:
    func init(self):
        pass
class B extends A:
    func hi(self):
        return 1
let b = B()
print(b is A, b is B, 3 is A, b is not A, 3 is not A)
let is = 5
print(is + 1)
