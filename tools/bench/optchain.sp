# optional chaining and ?? over sparse records
func run():
    let users = []
    for i in range(1000):
        if i % 3 == 0:
            users.append({name: "a", addr: {zip: i}})
        else:
            if i % 3 == 1:
                users.append({name: "b", addr: nil})
            else:
                users.append({name: "c"})
    let s = 0
    for r in range(6000):
        for u in users:
            s += u?.addr?.zip ?? 1
    print(s)
run()
