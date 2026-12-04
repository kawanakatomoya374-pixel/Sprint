# ffi.gc: a finalizer runs (on a later ffi.collect) after the view has been collected
import ffi
import gc
let freed = []
func make(tag):
    let a = ffi.array("i32", 4, [1, 2, 3, 4])
    ffi.gc(a, (p) => freed.append(tag))
    return a.get(2)
let sum = 0
for i in range(50):
    sum += make(i)
print(sum)
gc.collect()
ffi.collect()
print(len(freed) > 0)
print(freed.contains(0) or freed.contains(1) or len(freed) > 10)
