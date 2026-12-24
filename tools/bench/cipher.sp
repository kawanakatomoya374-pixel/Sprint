import str
# Vigenere encryption and decryption
func crypt(data, key, dir):
    let out = []
    let k = len(key)
    for i in range(len(data)):
        let c = data[i]
        if c >= 97 and c <= 122:
            c = 97 + (c - 97 + dir * (key[i % k] - 97) + 26) % 26
        out.append(c)
    return out
func run():
    let text = str.to_bytes("the quick brown fox jumps over the lazy dog. " * 500)
    let key = str.to_bytes("lemon")
    let check = 0
    for rep in range(200):
        let enc = crypt(text, key, 1)
        let dec = crypt(enc, key, -1)
        check += enc[rep] + dec[rep]
    let s = str.from_bytes(crypt(crypt(text, key, 1), key, -1))
    print(check, len(s), s.slice(0, 9))
run()
