# Array higher-order methods (each, map, filter, any, all, find, reduce), written in Sprint so the JIT can compile the loop
# and inline the callback. `array.map(f)` and friends are redirected here by the interpreter (see OP_INVOKE in vm_loop.inc);
# the native versions in lib_array.c stay as the fallback for bad arguments (they raise the error).
func __hof_each(t, f):
    for x in t:
        f(x)
func __hof_map(t, f):
    let r = []
    for x in t:
        r.append(f(x))
    return r
func __hof_filter(t, f):
    let r = []
    for x in t:
        if f(x):
            r.append(x)
    return r
func __hof_any(t, f):
    for x in t:
        if f(x):
            return true
    return false
func __hof_all(t, f):
    for x in t:
        if not f(x):
            return false
    return true
func __hof_find(t, f):
    for x in t:
        if f(x):
            return x
    return nil
func __hof_reduce(t, f, acc):
    for x in t:
        acc = f(acc, x)
    return acc
