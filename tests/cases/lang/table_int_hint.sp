# integer-key table reads/writes: the read remembers the entry, the write re-checks it
let a = {}
let b = {}
for i in range(50):
    a[i] = i
    b[i + 100] = i
let x = a[7]          # hint = entry of key 7 in a
b[7] = 1              # different table, same index: must not overwrite a different key
print(a[7], b[7], len(b))
let y = a[3]
a[3] = nil            # delete after read
a[3] = 99             # re-insert goes to a new entry
print(a[3], len(a))
let z = b[120]
for i in range(500):  # force rebuilds between read and write
    b[1000 + i] = i
b[120] = 5
print(b[120], len(b))
let m = a[12345]      # missing key reads nil, hint = -1
a[12345] = 1
print(m, a[12345])
