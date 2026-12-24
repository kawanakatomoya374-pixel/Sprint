import lpcc
let src = "#include <stdio.h>\nint main(void){ printf(\"%d\", 6*7); return 7; }\n"
let r = lpcc.run(src, "t.c", nil, true)
print(r.out, r.code, "ok")
