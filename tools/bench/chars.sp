# iterate the characters of a string
func run():
    let text = "the quick brown fox jumps over the lazy dog " * 200
    let s = 0
    for r in range(30):
        for i in range(len(text)):
            let c = text[i:i + 1]
            if c == " ":
                s += 1
            elif c in "aeiou":
                s += 100
    print(s)
run()
