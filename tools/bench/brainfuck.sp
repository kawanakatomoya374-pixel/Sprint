import str
# an interpreter for a small Brainfuck program
func fill(n, v):
    let a = []
    a.reserve(n)
    for i in range(n):
        a.append(v)
    return a
func run():
    let code = str.to_bytes("++++++++[>++++++++[>++++++++[>++++++++<-]<-]<-]>>>.")
    let jump = fill(len(code), 0)
    let stack = []
    for i in range(len(code)):
        if code[i] == 91:
            stack.append(i)
        elif code[i] == 93:
            let o = stack.pop()
            jump[o] = i
            jump[i] = o
    let out = 0
    for rep in range(1500):
        let tape = fill(16, 0)
        let p = 0
        let pc = 0
        while pc < len(code):
            let c = code[pc]
            if c == 43:
                tape[p] = (tape[p] + 1) % 256
            elif c == 45:
                tape[p] = (tape[p] + 255) % 256
            elif c == 62:
                p += 1
            elif c == 60:
                p -= 1
            elif c == 91:
                if tape[p] == 0:
                    pc = jump[pc]
            elif c == 93:
                if tape[p] != 0:
                    pc = jump[pc]
            elif c == 46:
                out += tape[p] + 1
            pc += 1
    print(out)
run()
