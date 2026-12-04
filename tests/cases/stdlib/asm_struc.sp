import asm
let src = "bits 32\nstruc Point\n.x: resd 1\n.y: resw 1\n.z: resb 3\nendstruc\nmov eax, Point.y\nmov ebx, Point_size\nistruc Point\n at Point.x, dd 0x11223344\n at Point.z, db 1, 2, 3\niend\n"
print(asm.assemble(src, {bits: 32}).bytes)
