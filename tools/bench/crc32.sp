# table-driven CRC-32 over a string
func run():
    let tab = []
    for i in range(256):
        let c = i
        for j in range(8):
            c = (c >> 1) ^ 0xEDB88320 if c & 1 == 1 else c >> 1
        tab.append(c)
    let s = "The quick brown fox jumps over the lazy dog. "
    let c = 0xFFFFFFFF
    for r in range(250000):
        for i in range(len(s)):
            c = tab[(c ^ s[i]) & 255] ^ (c >> 8)
    print(c ^ 0xFFFFFFFF)
run()
