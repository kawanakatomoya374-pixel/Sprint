enum A:
    X
    Y = 7
    Z
enum B:
    P
    Q
enum C:
    M
    N
const K = 41
const NAME = "nm"
const F = 1.5
const OFF = false
func shadow(A, K):
    return [A, K]
func usesK():
    return K + 1
func inner():
    let K = 5
    return K
func nested():
    return () => A.Y + K
print(A.X, A.Y, A.Z, A.nope)
print(shadow(1, 2), usesK(), inner(), nested()())
B.Q = 99
print(B.Q, B.P)
let c = C
c.N = 50
print(C.N, C.M)
print(NAME .. "!", F * 2, OFF, -K)
class T:
    let v = K
    func get(self):
        return self.v + A.Z
print(T().get())
match 7:
    case 7:
        print("seven")
let late = nil
try:
    print(g())
catch e:
    print(e)
const G = 3
func g():
    return G
print(g())
try:
    print(h())
catch e:
    print(e.message)
enum E:
    U
func h():
    return E.U
print(h())
