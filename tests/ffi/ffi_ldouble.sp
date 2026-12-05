import ffi
ffi.cdef("long double ld_mix(int a, long double x, double y, long double z); long double ld_sqrt2(void);")
ffi.cdef("double ld_apply(long double (*f)(long double, int), double v);")
ffi.cdef("struct LDS { char c; long double x; }; int lds_size(void); int lds_off(void); void lds_fill(struct LDS *s);")
let lib = ffi.open("build/libctest.so")
let f = lib.bind(["ld_mix", "ld_sqrt2", "ld_apply", "lds_size", "lds_off", "lds_fill"])
print(ffi.sizeof("long double"), ffi.sizeof("struct LDS"), f.lds_size(), ffi.offsetof("struct LDS", "x"), f.lds_off())
print(f.ld_mix(1, 2.5, 0.25, 3))
print(f.ld_sqrt2())
# callbacks: a long double argument comes from the stack, the result goes back in st(0)
print(f.ld_apply((x, k) => x * k + 0.5, 4.0))
# struct member and arrays
let s = ffi.new("struct LDS")
f.lds_fill(s)
print(s.c, s.x)
s.x = 1.25
print(s.x)
let a = ffi.array("f80", 3, [1.5, 2.5, 3.5])
print(a.get(1), a.count(), ffi.sizeof("long double[4]"))
