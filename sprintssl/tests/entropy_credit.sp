# add_entropy: the generator counts a source the embedder vouches for. Without getrandom/RDRAND it fails closed until 256 bits are credited
# (on a host that has getrandom this only checks that crediting is accepted and the output is not constant).
import sslcore

let a = sslcore.random(16)
sslcore.add_entropy(sslcore.from_str("jitter sample one"), 100)
sslcore.add_entropy(sslcore.from_str("jitter sample two"), 200)
let b = sslcore.random(16)
assert not sslcore.eq(a, b), "two outputs must differ"
print("entropy_credit ok")
