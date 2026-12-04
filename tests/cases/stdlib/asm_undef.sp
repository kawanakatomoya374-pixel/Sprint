import asm
print(asm.assemble("%define X 1\n%undef X\n%ifdef X\nnop\n%else\nhlt\n%endif", {}).bytes)
