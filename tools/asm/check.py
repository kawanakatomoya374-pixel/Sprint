#!/usr/bin/env python3
"""Compares the Sprint assembler (stdlib/asm.sp) with NASM on a generated corpus, per instruction and bit mode.
usage: python3 tools/asm/check.py [-v] [bits ...]     (needs nasm and build/sprint)"""
import subprocess, sys, os, tempfile, itertools, re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
R8 = ["al", "cl", "dl", "bl"]
R8H = ["ah", "ch", "dh", "bh"]
R16 = ["ax", "cx", "dx", "bx", "sp", "bp", "si", "di"]
R32 = ["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"]
R64 = ["rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15"]
R32X = R32 + ["r8d", "r9d", "r15d"]
R16X = R16 + ["r8w", "r15w"]
R8X = R8 + ["spl", "bpl", "sil", "dil", "r8b", "r15b"]
SEGS = ["es", "cs", "ss", "ds", "fs", "gs"]

def mems(bits):
    if bits == 16:
        return ["[bx]", "[si]", "[di]", "[bp]", "[bx+si]", "[bx+di]", "[bp+si]", "[bp+di]", "[bx+4]", "[bp+4]", "[si-2]", "[bx+si+300]",
                "[0x1234]", "[es:bx]", "[cs:di+8]", "[bp+0]", "[di+0x7f]", "[di+0x80]"]
    if bits == 32:
        return ["[eax]", "[ecx]", "[esp]", "[ebp]", "[eax+4]", "[ebp+0]", "[esp+8]", "[eax+ecx]", "[eax+ecx*4]", "[eax*2+0x10]", "[ebx+esi*8+0x1000]",
                "[0x12345678]", "[es:eax]", "[fs:0x10]", "[esp+ecx*2-4]", "[ebp+edi]", "[edi+0x80]", "[eax*8]"]
    return ["[rax]", "[rcx]", "[rsp]", "[rbp]", "[r12]", "[r13]", "[rax+4]", "[rbp+0]", "[rsp+8]", "[rax+rcx]", "[rax+rcx*4]", "[r8+r9*2+0x10]", "[rbx+rsi*8+0x1000]",
            "[0x12345678]", "[fs:0x10]", "[r12+rax]", "[r13+8]", "[eax]", "[rip+0x10]", "[rax*2+0x20]", "[gs:rax+rbx]", "[rdi+0x80]", "[r15+r14*8+0x7fffffff]"]

def regs(bits, size):
    if size == 8:
        return R8X if bits == 64 else R8 + R8H
    if size == 16:
        return R16X if bits == 64 else R16
    if size == 32:
        return R32X if bits == 64 else R32
    return R64

def corpus(bits):
    L = []
    sizes = [8, 16, 32] + ([64] if bits == 64 else [])
    kw = {8: "byte", 16: "word", 32: "dword", 64: "qword"}
    imm = {8: ["0", "1", "127", "-1", "255"], 16: ["0", "1", "127", "128", "-1", "-128", "0x1234", "65535"],
           32: ["0", "1", "127", "128", "-1", "0x12345678", "-0x80000000"], 64: ["0", "1", "127", "-1", "0x12345678", "-5"]}
    for op in ["add", "or", "adc", "sbb", "and", "sub", "xor", "cmp", "mov", "test", "xchg"]:
        for sz in sizes:
            rs = regs(bits, sz)
            pick = rs[:6] + rs[-2:]
            for a in pick:
                for b in pick[:5]:
                    L.append(f"{op} {a}, {b}")
                for m in mems(bits)[::2]:
                    L.append(f"{op} {a}, {m}")
                    L.append(f"{op} {m}, {a}")
                if op not in ("xchg",):
                    for i in imm[sz]:
                        L.append(f"{op} {a}, {i}")
            if op not in ("xchg",):
                for m in mems(bits)[::3]:
                    for i in imm[sz][:4]:
                        L.append(f"{op} {kw[sz]} {m}, {i}")
    for op in ["inc", "dec", "neg", "not", "mul", "div", "idiv", "imul"]:
        for sz in sizes:
            for a in regs(bits, sz)[:6]:
                L.append(f"{op} {a}")
            for m in mems(bits)[::3]:
                L.append(f"{op} {kw[sz]} {m}")
    for op in ["shl", "shr", "sar", "rol", "ror", "rcl", "rcr"]:
        for sz in sizes:
            for a in regs(bits, sz)[:4]:
                L += [f"{op} {a}, 1", f"{op} {a}, cl", f"{op} {a}, 3"]
            for m in mems(bits)[::4]:
                L += [f"{op} {kw[sz]} {m}, 1", f"{op} {kw[sz]} {m}, cl", f"{op} {kw[sz]} {m}, 5"]
    for sz in sizes[1:]:
        rs = regs(bits, sz)[:5]
        for a in rs:
            for b in rs[:3]:
                L += [f"imul {a}, {b}", f"imul {a}, {b}, 5", f"imul {a}, {b}, 1000", f"movzx {a}, {R8[1]}", f"bsf {a}, {b}", f"bsr {a}, {b}",
                      f"bt {a}, {b}", f"bts {a}, {b}", f"btr {a}, {b}", f"btc {a}, {b}", f"cmovz {a}, {b}", f"cmovl {a}, {b}", f"xadd {a}, {b}", f"cmpxchg {a}, {b}"]
            L += [f"bt {a}, 5", f"lea {a}, [{regs(bits, 16 if bits == 16 else (32 if bits == 32 else 64))[3]}+4]"]
            for m in mems(bits)[::2]:
                L += [f"lea {a}, {m}", f"movzx {a}, byte {m}", f"movsx {a}, byte {m}", f"cmovne {a}, {m}"]
                if sz == 32:
                    L += [f"movzx {a}, word {m}", f"movsx {a}, word {m}"]
    for sz in [16, 32] + ([64] if bits == 64 else []):
        for a in regs(bits, sz)[:6]:
            L += [f"movzx {a}, bl", f"movsx {a}, cl"]
            if sz != 16:
                L += [f"movzx {a}, bx", f"movsx {a}, dx"]
    for a in R8X[:4]:
        L += [f"set{c} {a}" for c in ("z", "ne", "l", "ge", "a")]
    # push / pop
    for sz in ([16] if bits == 16 else [16, 32] if bits == 32 else [16, 64]) + ([32] if bits == 16 else []):
        for a in regs(bits, sz)[:5]:
            L += [f"push {a}", f"pop {a}"]
    if bits == 16:
        L += ["push 5", "push 1000", "push word 5", "push dword 5", "push dword 100000", "push eax", "pop eax", "pushf", "pushfd", "popf", "popfd", "pusha", "popa", "pushad", "popad"]
        L += [f"push {s}" for s in SEGS] + [f"pop {s}" for s in SEGS if s != "cs"]
    elif bits == 32:
        L += ["push 5", "push 1000", "push word 5", "pushf", "popf", "pushfd", "popfd", "pusha", "popa", "pushad", "popad", "pushaw", "pushfw"]
        L += [f"push {s}" for s in SEGS] + [f"pop {s}" for s in SEGS if s != "cs"]
    else:
        L += ["push 5", "push 1000", "pushfq", "popfq", "pushf", "popf", "push fs", "push gs", "pop fs", "pop gs"]
    for m in mems(bits)[::2]:
        L += [f"push {kw[16 if bits == 16 else (32 if bits == 32 else 64)]} {m}", f"pop {kw[16 if bits == 16 else (32 if bits == 32 else 64)]} {m}"]
    # mov with segment / control registers
    for s in SEGS:
        L += [f"mov ax, {s}", f"mov {s}, ax", f"mov {s}, bx"] + [f"mov {s}, {m}" for m in mems(bits)[:3]] + [f"mov {m}, {s}" for m in mems(bits)[:3]]
        if bits != 64:
            L += [f"mov eax, {s}", f"mov {s}, eax"]
    for cr in ["cr0", "cr2", "cr3", "cr4"]:
        for r in (R32[:4] if bits != 64 else R64[:3] + ["r8", "r9"]):
            L += [f"mov {r}, {cr}", f"mov {cr}, {r}"]
    for dr in ["dr0", "dr3", "dr7"]:
        for r in (R32[:3] if bits != 64 else R64[:3]):
            L += [f"mov {r}, {dr}", f"mov {dr}, {r}"]
    L += ["mov al, [0x1234]", "mov [0x1234], al", "mov ax, [0x1234]", "mov [0x1234], ax", "mov eax, [0x1234]", "mov [0x1234], eax", "mov [es:0x10], al"]
    # control flow with absolute targets (no labels)
    L += ["ret", "ret 4", "retf", "retf 8", "iret", "int 0x10", "int 3", "int3", "into", "leave", "enter 16, 0"]
    L += ["jmp ax", "jmp bx", "call ax", "jmp [bx]", "call [bx]", "jmp word [bx]", "call word [bx]", "jmp far [bx]", "call far [bx]"]
    if bits == 16:
        L += ["jmp 0x1234:0x5678", "call 0x1234:0x5678", "jmp dword 0x8:0x12345", "jmp eax", "call eax", "jmp dword [bx]", "call dword [bx]", "jmp far dword [bx]"]
    elif bits == 32:
        L += ["jmp 0x8:0x12345678", "call 0x8:0x12345678", "jmp eax", "call eax", "jmp dword [eax]", "jmp far [eax]", "call far [eax]"]
    else:
        L += ["jmp rax", "call rax", "jmp qword [rax]", "call qword [rax+8]", "jmp r9", "call r10"]
    for op in ["lgdt", "lidt", "sgdt", "sidt", "invlpg", "lldt", "ltr", "sldt", "str", "smsw", "lmsw", "verr", "verw"]:
        for m in mems(bits)[:4]:
            L.append(f"{op} {m}")
    L += ["lldt ax", "ltr ax", "smsw ax", "lmsw ax", "sldt ax", "str ax", "sldt bx"]
    for io in ["in al, 0x60", "in ax, 0x60", "in al, dx", "in ax, dx", "in eax, dx", "in eax, 0x60", "out 0x60, al", "out 0x60, ax", "out dx, al", "out dx, ax", "out dx, eax", "out 0x60, eax"]:
        L.append(io)
    ns = ["nop", "hlt", "cli", "sti", "cld", "std", "clc", "stc", "cmc", "wait", "lahf", "sahf", "cpuid", "rdtsc", "rdmsr", "wrmsr", "syscall", "sysret", "ud2", "wbinvd",
          "invd", "clts", "pause", "xlatb", "lfence", "mfence", "sfence", "swapgs", "cbw", "cwde", "cwd", "cdq", "movsb", "movsw", "movsd", "cmpsb", "cmpsw", "cmpsd",
          "stosb", "stosw", "stosd", "lodsb", "lodsw", "lodsd", "scasb", "scasw", "scasd", "insb", "insw", "insd", "outsb", "outsw", "outsd",
          "rep movsb", "rep movsw", "rep movsd", "rep stosb", "rep stosw", "rep stosd", "repe cmpsb", "repne scasb", "lock inc dword [eax]", "rep insb", "rep outsw"]
    if bits == 64:
        ns += ["cdqe", "cqo", "movsq", "stosq", "lodsq", "scasq", "cmpsq", "rep movsq", "rep stosq", "iretq", "retfq"]
    L += ns
    for r in (R32 if bits != 64 else R32[:4] + ["r9d"]) + (R64[:3] if bits == 64 else []):
        L.append(f"bswap {r}")
    if bits == 64:
        L += ["movsxd rax, ebx", "movsxd rcx, dword [rax]", "movsxd r9, r10d", "mov rax, 0x123456789abc", "mov rax, 5", "mov rax, -5", "mov r9, 0x123456789abcdef0", "mov r9, 1"]
        L += ["xchg rax, rbx", "xchg r8, rax", "xchg rcx, rdx", "inc rax", "dec r9", "inc dword [rax]"]
        L += ["add al, spl", "mov sil, al", "mov dil, 5", "mov r8b, 5", "movzx eax, sil"]
    L += ["xchg ax, bx", "xchg bx, ax", "xchg eax, ebx", "xchg al, bl", "xchg [bx], al", "nop"]
    L += ["jcxz 0", "loop 0", "loope 0", "loopne 0"]
    xs = ["xmm0", "xmm1", "xmm7"] + (["xmm8", "xmm15"] if bits == 64 else [])
    two = ["movaps", "movups", "movapd", "movupd", "movss", "movsd", "movdqa", "movdqu", "andps", "andpd", "orps", "xorps", "xorpd", "ucomiss", "ucomisd", "comiss", "comisd",
           "cvtss2sd", "cvtsd2ss", "pxor", "por", "pand", "paddb", "paddd", "paddq", "psubd", "pcmpeqb", "pcmpeqd", "pmuludq", "punpcklbw", "punpckldq", "punpcklqdq"]
    two += [a + b for a in ("add", "sub", "mul", "div", "min", "max", "sqrt") for b in ("ps", "pd", "ss", "sd")]
    for op in two:
        for a in xs[:3]:
            for b in xs[:3]:
                L.append(f"{op} {a}, {b}")
            for m in mems(bits)[:4]:
                L.append(f"{op} {a}, {m}")
        if op.startswith("mov"):
            for m in mems(bits)[:3]:
                L.append(f"{op} {m}, xmm1")
        for a in xs[3:]:
            L.append(f"{op} {a}, xmm1")
    for op in ["pshufd", "shufps", "pshuflw"]:
        L += [f"{op} xmm1, xmm2, 0x1b", f"{op} xmm0, [{'bx' if bits == 16 else 'eax'}], 3"]
    for r in (R32[:3] + (R64[:2] + ["r9"] if bits == 64 else [])):
        for op in ["cvtsi2sd", "cvtsi2ss"]:
            L += [f"{op} xmm1, {r}"]
        L += [f"cvttsd2si {r}, xmm1", f"cvttss2si {r}, xmm2", f"cvtsd2si {r}, xmm0"]
        if len(r) == 3 and r.startswith("e") or r.endswith("d"):
            L += [f"movd xmm1, {r}", f"movd {r}, xmm1"]
        if r.startswith("r") and not r.endswith("d"):
            L += [f"movq xmm1, {r}", f"movq {r}, xmm1"]
    L += ["movq xmm1, xmm2", "movq xmm1, [" + ("bx" if bits == 16 else "eax") + "]", "movq [" + ("bx" if bits == 16 else "eax") + "], xmm1",
          "movd xmm1, [" + ("bx" if bits == 16 else "eax") + "]", "cvtsi2sd xmm1, dword [" + ("bx" if bits == 16 else "eax") + "]"]
    L += simd_corpus(bits) + x87_corpus(bits) + sys_corpus(bits) + evex_corpus(bits)
    return L


def simd_corpus(bits):
    """SSE3..SSE4, AES, AVX/AVX2/FMA/BMI forms (names read from the SIMD_TABLE in stdlib/asm.sp)"""
    src = open(os.path.join(ROOT, "stdlib", "asm.sp")).read()
    ents = re.findall(r'"([a-z0-9]+) (-|66|f2|f3) (0f|0f38|0f3a) ([0-9a-f]{2}) (x|X|xi|Xi|xc)"', src)
    L = []
    m = "[" + ("bx" if bits == 16 else "eax") + "]"
    xs = ["xmm0", "xmm3", "xmm7"] + (["xmm9", "xmm15"] if bits == 64 else [])
    ys = ["ymm0", "ymm3", "ymm7"] + (["ymm9", "ymm15"] if bits == 64 else [])
    two = set(["movaps", "movups", "movapd", "movupd", "movdqa", "movdqu", "ucomiss", "ucomisd", "comiss", "comisd", "cvtps2pd", "sqrtps", "sqrtpd", "pshufd", "pshuflw", "pshufhw"])
    for name, pre, mp, opc, kind in ents:
        k = kind.lower()
        if k == "xc":
            for r in ["eax", "ecx"] + (["r9d"] if bits == 64 else []):
                L.append(f"{name} {r}, xmm1")
            if bits != 64 or True:
                L.append(f"v{name} eax, xmm1")
            if name == "pmovmskb":
                L.append("vpmovmskb eax, ymm2")
            continue
        imm = ", 5" if k == "xi" else ""
        two_op = kind.startswith("X") or name in two
        for a in xs[:4]:
            L.append(f"{name} {a}, xmm1{imm}")
        L.append(f"{name} xmm2, {m}{imm}")
        if name.startswith("sha"):
            continue
        # VEX
        if two_op:
            for a, b in zip(xs, xs[::-1]):
                L.append(f"v{name} {a}, {b}{imm}")
            for a, b in zip(ys, ys[::-1]):
                L.append(f"v{name} {a}, {b}{imm}")
            L.append(f"v{name} xmm2, {m}{imm}")
            L.append(f"v{name} ymm2, yword {m}{imm}")
        else:
            for a, b, c in zip(xs, xs[::-1], xs[1:] + xs[:1]):
                L.append(f"v{name} {a}, {b}, {c}{imm}")
            for a, b, c in zip(ys, ys[::-1], ys[1:] + ys[:1]):
                L.append(f"v{name} {a}, {b}, {c}{imm}")
            L.append(f"v{name} xmm2, xmm3, {m}{imm}")
            L.append(f"v{name} ymm2, ymm3, yword {m}{imm}")
    # the base SSE table in VEX form
    for name in ["movaps", "movups", "movapd", "movupd", "movdqa", "movdqu", "andps", "andpd", "andnps", "orps", "xorps", "xorpd", "ucomiss", "ucomisd", "comiss", "comisd",
                 "pxor", "por", "pand", "pandn", "paddb", "paddw", "paddd", "paddq", "psubb", "psubw", "psubd", "psubq", "pcmpeqb", "pcmpeqw", "pcmpeqd", "pmuludq", "pmullw", "pmaddwd",
                 "punpcklbw", "punpcklwd", "punpckldq", "punpcklqdq", "cvtps2pd", "pshufd", "pshuflw", "pshufhw", "shufps", "shufpd"] + [a + b for a in ("add", "sub", "mul", "div", "min", "max", "sqrt") for b in ("ps", "pd", "ss", "sd")]:
        imm = ", 3" if name in ("pshufd", "pshuflw", "pshufhw", "shufps", "shufpd") else ""
        two_op = name in two
        scalar = name.endswith("ss") or name.endswith("sd")
        if two_op:
            L += [f"v{name} xmm1, xmm2{imm}", f"v{name} ymm1, ymm2{imm}", f"v{name} xmm9, {m}{imm}" if bits == 64 else f"v{name} xmm1, {m}{imm}"]
        elif name in ("sqrtss", "sqrtsd"):
            L += [f"v{name} xmm1, xmm2, xmm3", f"v{name} xmm1, xmm2, {m}"]
        else:
            L += [f"v{name} xmm1, xmm2, xmm3{imm}", f"v{name} xmm1, xmm2, {m}{imm}"]
            if not scalar:
                L += [f"v{name} ymm1, ymm2, ymm3{imm}", f"v{name} ymm1, ymm2, yword {m}{imm}"]
        if name.startswith("mov") and name != "movss" and name != "movsd":
            L += [f"v{name} {m}, xmm1", f"v{name} yword {m}, ymm1"]
    L += ["vmovss xmm1, xmm2, xmm3", "vmovss xmm1, " + m, "vmovss " + m + ", xmm1", "vmovsd xmm1, xmm2, xmm3", "vmovsd xmm1, " + m, "vmovsd " + m + ", xmm1",
          "vzeroupper", "vzeroall", "vmovd xmm1, eax", "vmovd eax, xmm1", "vmovd xmm1, " + m, "vmovq xmm1, xmm2", "vmovq xmm1, " + m, "vmovq " + m + ", xmm1",
          "vbroadcastss ymm1, " + m, "vbroadcastss xmm1, xmm2", "vbroadcastsd ymm1, xmm2", "vpbroadcastb ymm1, xmm2", "vpbroadcastd xmm1, " + m, "vpbroadcastq ymm3, xmm4",
          "vpermq ymm1, ymm2, 0x1b", "vpermd ymm1, ymm2, ymm3", "vperm2f128 ymm1, ymm2, ymm3, 0x20", "vperm2i128 ymm1, ymm2, ymm3, 0x31", "vpermilps xmm1, xmm2, xmm3", "vpermps ymm1, ymm2, ymm3",
          "vinsertf128 ymm1, ymm2, xmm3, 1", "vinserti128 ymm1, ymm2, " + m + ", 0", "vextractf128 xmm1, ymm2, 1", "vextracti128 " + m + ", ymm2, 1",
          "vpblendd ymm1, ymm2, ymm3, 0x55", "vblendvps ymm1, ymm2, ymm3, ymm4", "vpblendvb xmm1, xmm2, xmm3, xmm4", "vpsllvd ymm1, ymm2, ymm3", "vpsrlvq ymm1, ymm2, ymm3",
          "vpsllw ymm1, ymm2, xmm3", "vpslld xmm1, xmm2, 5", "vpsrlq ymm1, ymm2, 7", "vpsrldq ymm1, ymm2, 3", "vpsrad xmm1, xmm2, xmm3", "vpmaskmovd ymm1, ymm2, " + m, "vpmaskmovd " + m + ", ymm2, ymm3",
          "vmaskmovps ymm1, ymm2, " + m, "vtestps ymm1, ymm2", "vpmovmskb eax, xmm1", "vmovmskps eax, ymm1", "vcvtps2ph xmm1, ymm2, 4", "vcvtph2ps ymm1, xmm2",
          "vldmxcsr " + m, "vstmxcsr " + m, "vmovntps " + m + ", xmm1", "vmovntdq " + m + ", ymm1",
          "pextrb eax, xmm1, 3", "pextrw eax, xmm1, 3", "pextrd eax, xmm1, 1", "pextrb " + m + ", xmm1, 3", "pinsrb xmm1, eax, 2", "pinsrw xmm1, eax, 2", "pinsrd xmm1, eax, 1", "extractps eax, xmm1, 2",
          "psllw xmm1, 3", "pslld xmm1, 3", "psllq xmm1, 3", "psrlq xmm1, 3", "psrad xmm1, 3", "psrldq xmm1, 3", "pslldq xmm1, 3", "psllw xmm1, xmm2",
          "blendvps xmm1, xmm2, xmm0", "blendvpd xmm1, xmm2", "pblendvb xmm1, " + m + ", xmm0", "sha256rnds2 xmm1, xmm2, xmm0", "sha1rnds4 xmm1, xmm2, 2",
          "movntps " + m + ", xmm1", "movntdq " + m + ", xmm1", "cmpeqps xmm1, xmm2", "cmpltsd xmm1, xmm2", "cmpnlepd xmm1, " + m, "vcmpeqps ymm1, ymm2, ymm3", "vcmpltsd xmm1, xmm2, xmm3",
          "cmpps xmm1, xmm2, 5", "vcmpps xmm1, xmm2, xmm3, 5"]
    for r in (["eax", "ecx"] + (["rax", "r9"] if bits == 64 else [])):
        w = r.startswith("r") and not r.endswith("d") and len(r) <= 3 and r[1:2] != "c" or r in ("rax", "r9")
        L += [f"vcvtsi2sd xmm1, xmm2, {r}", f"vcvtsi2ss xmm1, xmm2, {r}", f"vcvttsd2si {r}, xmm1", f"vcvtss2si {r}, xmm2"]
    for op in ["fmadd", "fmsub", "fnmadd", "fnmsub"]:
        for o3 in ["132", "213", "231"]:
            for sf in ["ps", "pd", "ss", "sd"]:
                n = f"v{op}{o3}{sf}"
                L += [f"{n} xmm1, xmm2, xmm3", f"{n} xmm1, xmm2, {m}"]
                if sf in ("ps", "pd"):
                    L += [f"{n} ymm1, ymm2, ymm3"]
    for o3 in ["132", "213", "231"]:
        for sf in ["ps", "pd"]:
            L += [f"vfmaddsub{o3}{sf} ymm1, ymm2, ymm3", f"vfmsubadd{o3}{sf} xmm1, xmm2, {m}"]
    for r in ["eax", "ecx", "ebx"] + (["rax", "r9", "r15"] if bits == 64 else []):
        for r2 in ["ecx", "edx"] if r.startswith("e") else ["rcx", "r10"]:
            if bits != 64 and r2.startswith("r"):
                continue
            L += [f"andn {r}, {r2}, {r}", f"bextr {r}, {r2}, {r}", f"bzhi {r}, {r2}, {r}", f"pdep {r}, {r2}, {r}", f"pext {r}, {r2}, {r}", f"mulx {r}, {r2}, {r}",
                  f"sarx {r}, {r2}, {r}", f"shlx {r}, {r2}, {r}", f"shrx {r}, {r2}, {r}", f"rorx {r}, {r2}, 5", f"blsr {r}, {r2}", f"blsmsk {r}, {r2}", f"blsi {r}, {r2}"]
        L += [f"andn {r}, {r}, " + ("q" if r[0] == "r" and len(r) <= 3 and not r.endswith("d") else "d") + "word " + m, f"blsr {r}, " + ("q" if r[0] == "r" and len(r) <= 3 and not r.endswith("d") else "d") + "word " + m]
    if bits == 64:
        L += ["vaddps ymm1, ymm2, [rip+0x10]", "vpxor ymm1, ymm2, [r8+r9*4+0x40]", "vmovups ymm8, [rsp+0x100]", "vaddpd ymm1, ymm2, [fs:rax]", "vaddps xmm1, xmm2, [eax]",
              "vpshufb ymm14, ymm15, [r13+8]"]
    return L

def x87_corpus(bits):
    m = "[" + ("bx" if bits == 16 else "eax") + "]"
    L = []
    for n in "fld1 fldl2t fldl2e fldpi fldlg2 fldln2 fldz fchs fabs ftst fxam f2xm1 fyl2x fptan fpatan fxtract fprem1 fdecstp fincstp fprem fyl2xp1 fsqrt fsincos frndint fscale fsin fcos fnop fcompp fucompp fninit finit fnclex fclex fxch fwait".split():
        L.append(n)
    for sz in ("dword", "qword", "tword"):
        L += [f"fld {sz} {m}", f"fstp {sz} {m}"]
    for sz in ("dword", "qword"):
        L += [f"fst {sz} {m}"]
    for sz in ("word", "dword", "qword"):
        L += [f"fild {sz} {m}", f"fistp {sz} {m}", f"fisttp {sz} {m}"]
    for sz in ("word", "dword"):
        L += [f"fist {sz} {m}"]
    for op in ["fadd", "fmul", "fcom", "fcomp", "fsub", "fsubr", "fdiv", "fdivr"]:
        L += [f"{op} dword {m}", f"{op} qword {m}", f"{op} st1", f"{op} st0, st3", f"{op} st(2)"]
        if op not in ("fcom", "fcomp"):
            L += [f"{op} st2, st0", f"{op}p st3, st0", f"{op}p st1", f"{op}p", f"{op}p st(4), st0"]
        else:
            L += [op]
    for op in ["fiadd", "fimul", "ficom", "ficomp", "fisub", "fisubr", "fidiv", "fidivr"]:
        L += [f"{op} word {m}", f"{op} dword {m}"]
    for op in ["fld", "fst", "fstp", "fxch", "fucom", "fucomp", "ffree"]:
        L += [f"{op} st3", f"{op} st(5)"]
    for op in ["fcmovb", "fcmove", "fcmovbe", "fcmovu", "fcmovnb", "fcmovne", "fcmovnbe", "fcmovnu", "fcomi", "fucomi", "fcomip", "fucomip"]:
        L += [f"{op} st0, st2", f"{op} st3"]
    for op in ["fldcw", "fnstcw", "fstcw", "fnstsw", "fstsw", "fldenv", "fnstenv", "fstenv", "frstor", "fnsave", "fsave", "fbld", "fbstp"]:
        L += [f"{op} {m}"]
    L += ["fnstsw ax", "fstsw ax", "fxsave " + m, "fxrstor " + m, "ldmxcsr " + m, "stmxcsr " + m, "xsave " + m, "xrstor " + m, "xsaveopt " + m, "clflush " + m]
    if bits == 64:
        L += ["fxsave64 [rax]", "xsave64 [rax]", "fld tword [rip+8]", "fadd qword [r9+rax*8]"]
    return L

def sys_corpus(bits):
    m = "[" + ("bx" if bits == 16 else "eax") + "]"
    L = "vmcall vmlaunch vmresume vmxoff vmfunc xend xtest clac stac xsetbv rdpkru wrpkru serialize endbr64 endbr32 vmmcall vmrun vmload vmsave stgi clgi skinit invlpga clzero wbnoinvd getsec salc".split()
    if bits != 64:
        L += ["aaa", "aas", "daa", "das", "aam", "aad", "aam 5", "aad 3", "arpl ax, bx", "arpl [bx], cx" if bits == 16 else "arpl [eax], cx", "bound ax, " + m, "bound eax, " + m]
    for op in "prefetchnta prefetcht0 prefetcht1 prefetcht2 prefetchw clflushopt clwb cldemote vmxon vmclear vmptrld vmptrst xsavec xsaves xrstors".split():
        L += [f"{op} {m}"]
    rs = ["ax", "bx", "eax", "ecx"] + (["rax", "r9", "r9d", "r10w"] if bits == 64 else [])
    for r in rs:
        L += [f"rdrand {r}", f"rdseed {r}", f"lar {r}, bx", f"lsl {r}, {m}", f"lar {r}, word {m}"]
        if r[0] != "r" or True:
            L += [f"movbe {r}, {m}", f"movbe {m}, {r}"]
    # (16-bit mode with 32-bit operands of these: NASM leaves out the operand-size prefix, not worth mirroring)
    for r in ([] if bits == 16 else ["eax", "ebx"]) + (["rax", "r9"] if bits == 64 else []):
        L += [f"adcx {r}, ecx" if r[0] == "e" else f"adcx {r}, rcx", f"adox {r}, {m}", f"movnti {m}, {r}", f"invpcid {r}, {m}" if bits != 16 else "nop"]
        for s in ["bl", "cx", "ecx", m, "byte " + m, "word " + m, "dword " + m]:
            L += [f"crc32 {r}, {s}"]
        if r[0] == "r":
            L += [f"crc32 {r}, rcx", f"crc32 {r}, qword {m}", f"rdfsbase {r}", f"wrgsbase {r}", f"rdgsbase {r}", f"wrfsbase {r}"]
        L += [f"vmread {r}, {r}", f"vmwrite {r}, {r}", f"vmread {m}, {r}", f"vmwrite {r}, {m}"]
    L += ["rdpid eax" if bits != 64 else "rdpid rax", "lfs eax, " + m, "lgs ax, " + m, "lss eax, " + m, "ud0 eax, " + m, "ud1 eax, ebx", "xabort 5"] + ([] if bits == 16 else ["movdiri " + m + ", eax", "movdir64b eax, " + m])
    return L

def evex_corpus(bits):
    """AVX-512: names and forms are read from the EVEX_TABLE in stdlib/asm.sp"""
    if bits != 64:
        return []
    src = open(os.path.join(ROOT, "stdlib", "asm.sp")).read()
    ents = re.findall(r'"(v[a-z0-9_]+) (-|66|f2|f3) ([123]) ([0-9a-f]{2}) ([01]) (rvmi_k|rvm_k|rvmi|rvm|rmi|rm|mri|mr|vmi|gpr) (fvm|fv|t1s|t1b|t1w|hvm|qvm|ovm|m128|t4|t8|n8)(?=[ "])', src)
    L = []
    Z = lambda n: f"zmm{n}"
    for name, pre, mp, opc, w, form, tup in ents:
        if name == "vcvtneps2bf16":     # nasm 2.16 encodes the destination in EVEX.vvvv for xmm sources; checked against GNU as in ext_corpus
            continue
        n = name[:-2] if name.endswith("_i") or name.endswith("_g") else name
        imm = ", 5"
        mems = ["[rax]", "[rax+64]", "[rax+128]", "[rsp+0x1000]", "[rax+rcx*4+0x40]", "[rip+0x20]", "[r13-0x80]"]
        scalar = tup == "t1s" and form in ("rvm", "rvmi", "rvmi_k")
        sizes = ["zmm", "ymm", "xmm"] if not scalar else ["xmm"]
        for sz in sizes:
            a, b, c = f"{sz}1", f"{sz}2", f"{sz}3"
            hi = f"{sz}17", f"{sz}18", f"{sz}30"
            src_sz = {"hvm": {"zmm": "ymm", "ymm": "xmm", "xmm": "xmm"}, "qvm": {"zmm": "xmm", "ymm": "xmm", "xmm": "xmm"}, "ovm": {"zmm": "xmm", "ymm": "xmm", "xmm": "xmm"},
                      "m128": {"zmm": "xmm", "ymm": "xmm", "xmm": "xmm"}}.get(tup, {}).get(sz, sz)
            if tup in ("t1s", "t1b", "t1w", "t4", "n8") and form in ("rm", "gpr") and not scalar:
                src_sz = "xmm"
            bs = f"{src_sz}3"
            kw = ""
            if form == "rvm" or form == "rvmi":
                ii = imm if form == "rvmi" else ""
                if tup == "m128":
                    bs = "xmm3"
                L += [f"{n} {a}, {b}, {bs}{ii}", f"{n} {a}{{k1}}, {b}, {bs}{ii}", f"{n} {a}{{k2}}{{z}}, {b}, {bs}{ii}", f"{n} {hi[0]}, {hi[1]}, {hi[2]}{ii}"]
                for m in mems:
                    L += [f"{n} {a}, {b}, {m}{ii}", f"{n} {a}{{k3}}, {b}, {m}{ii}"]
                if tup == "fv":
                    el = 8 if w == "1" else 4
                    cnt = {"zmm": 64, "ymm": 32, "xmm": 16}[sz] // el
                    L += [f"{n} {a}, {b}, [rax]{{1to{cnt}}}{ii}", f"{n} {a}{{k1}}, {b}, [rax+8]{{1to{cnt}}}{ii}"]
                if sz == "zmm" and tup in ("fv", "t1s"):
                    L += [f"{n} {a}, {b}, {c}, {{rn-sae}}{ii}" if not ii else f"{n} {a}, {b}, {c}, {{sae}}{ii}", f"{n} {a}, {b}, {c}, {{rz-sae}}{ii}" if not ii else f"{n} {a}, {b}, {c}{ii}, {{sae}}"]
            elif form == "rm" or form == "rmi":
                ii = imm if form == "rmi" else ""
                L += [f"{n} {a}, {bs}{ii}", f"{n} {a}{{k1}}{{z}}, {bs}{ii}", f"{n} {hi[0]}, {src_sz}30{ii}"]
                for m in mems:
                    L += [f"{n} {a}, {m}{ii}", f"{n} {a}{{k2}}, {m}{ii}"]
                if tup == "fv":
                    el = 8 if w == "1" else 4
                    cnt = {"zmm": 64, "ymm": 32, "xmm": 16}[sz] // el
                    L += [f"{n} {a}, [rax]{{1to{cnt}}}{ii}"]
            elif form == "mr" or form == "mri":
                ii = imm if form == "mri" else ""
                dsz = {"t4": "xmm", "t8": "ymm"}.get(tup, sz)
                for m in mems:
                    L += [f"{n} {m}, {sz}1{ii}" if form == "mr" else f"{n} {m}, zmm1{ii}", f"{n} {m}{{k1}}, {sz}2{ii}" if form == "mr" else f"{n} {m}{{k1}}, zmm2{ii}"]
                if form == "mri":
                    L += [f"{n} {dsz}1, zmm2{ii}", f"{n} {dsz}1{{k1}}{{z}}, zmm2{ii}"]
                else:
                    L += [f"{n} {sz}1, {sz}2", f"{n} {sz}1{{k1}}, {sz}2"]
            elif form == "vmi":
                L += [f"{n} {a}, {b}, 3", f"{n} {a}{{k1}}, {b}, 3", f"{n} {a}, [rax+64], 3"]
                if tup == "fv":
                    el = 8 if w == "1" else 4
                    L += [f"{n} {a}, [rax]{{1to{{64 // el if sz == 'zmm' else (32 // el if sz == 'ymm' else 16 // el)}}}}, 3"]
            elif form == "gpr":
                L += [f"{n} {a}, eax", f"{n} {a}{{k1}}, eax", f"{n} {a}, rax", f"{n} {a}, r9d"]
            elif form == "rvm_k" or form == "rvmi_k":
                ii = imm if form == "rvmi_k" else ""
                L += [f"{n} k1, {a}, {c}{ii}", f"{n} k2{{k3}}, {a}, {c}{ii}"] + [f"{n} k1, {a}, {m}{ii}" for m in mems]
                if tup == "fv":
                    el = 8 if w == "1" else 4
                    cnt = {"zmm": 64, "ymm": 32, "xmm": 16}[sz] // el
                    L += [f"{n} k1, {a}, [rax]{{1to{cnt}}}{ii}"]
    # a few explicit ones
    L += ["vmovss xmm1, xmm2, xmm3", "vmovss xmm1{k1}{z}, [rax]", "vmovss [rax]{k1}, xmm1", "vmovsd xmm17, [rax+8]", "vmovsd [rax+16], xmm20",
          "vaddps zmm1, zmm2, zmm3, {rd-sae}", "vmaxps zmm1, zmm2, zmm3, {sae}", "vcvtdq2ps zmm1, zmm2, {ru-sae}",
          "vfmadd231ps zmm1, zmm2, zmm3", "vfmadd132pd zmm1{k1}, zmm2, [rax]{1to8}", "vfnmsub213ss xmm1, xmm2, xmm3, {rn-sae}", "vfmaddsub231ps zmm1, zmm2, zmm3",
          "vpcmpltd k1, zmm1, zmm2", "vpcmpeqd k1{k2}, zmm1, [rax]{1to16}"]
    for sz in "wbdq":
        L += [f"kmov{sz} k1, k2", f"kmov{sz} k1, [rax]", f"kmov{sz} [rax], k1", f"kmovw k1, eax", f"kmovd k1, eax", f"kmovq k1, rax", f"kmovb k1, eax", f"kmovw eax, k1", f"kmovd eax, k2", f"kmovq rax, k3",
              f"kand{sz} k1, k2, k3", f"kandn{sz} k1, k2, k3", f"kor{sz} k1, k2, k3", f"kxor{sz} k1, k2, k3", f"kxnor{sz} k1, k2, k3", f"kadd{sz} k1, k2, k3", f"knot{sz} k1, k2",
              f"kortest{sz} k1, k2", f"ktest{sz} k1, k2", f"kshiftl{sz} k1, k2, 3", f"kshiftr{sz} k1, k2, 3"]
    L += ["kunpckbw k1, k2, k3", "kunpckwd k1, k2, k3", "kunpckdq k1, k2, k3"]
    # plain AVX forms must keep working with the dispatch
    for i, (nm, d) in enumerate([("vpgatherdd", "xmm"), ("vpgatherdq", "xmm"), ("vgatherdps", "ymm"), ("vgatherdpd", "xmm"), ("vpgatherqq", "ymm"), ("vgatherqps", "xmm")]):
        L += [f"{nm} {d}1, [rax+{d}2*4], {d}3", f"{nm} {d}1, [rax+{d}2*8+16], {d}3", f"{nm} {d}9, [r8+{d}10*2], {d}11"]
    for nm in ["vpgatherdd", "vpgatherdq", "vpgatherqd", "vpgatherqq", "vgatherdps", "vgatherdpd", "vgatherqps", "vgatherqpd"]:
        for d in ["zmm", "ymm", "xmm"]:
            L += [f"{nm} {d}1{{k1}}, [rax+{d}2*4]", f"{nm} {d}1{{k2}}, [rbx+{d}18*8+0x40]", f"{nm} {d}9{{k1}}, [r9+{d}30*2+0x200]", f"{nm} xmm1{{k1}}, [rax+{d}2*4]", f"{nm} ymm1{{k1}}, [rax+{d}2*4]"]
    for nm in ["vpscatterdd", "vpscatterdq", "vpscatterqd", "vpscatterqq", "vscatterdps", "vscatterdpd", "vscatterqps", "vscatterqpd"]:
        for d in ["zmm", "ymm", "xmm"]:
            L += [f"{nm} [rax+{d}2*4]{{k1}}, {d}3", f"{nm} [rdx+{d}20*8+8]{{k3}}, {d}9", f"{nm} [rax+{d}2*4]{{k1}}, xmm3", f"{nm} [rax+{d}2*4]{{k1}}, ymm3"]
    L += ["vaddps ymm1, ymm2, ymm3", "vaddps xmm1, xmm2, [rax]", "vpxor ymm1, ymm2, ymm3", "vmovaps ymm1, [rax]", "vpermq ymm1, ymm2, 3", "vpslld ymm1, ymm2, 3", "vpbroadcastd ymm1, xmm2"]
    return L

def ext_entries():
    src = open(os.path.join(ROOT, "stdlib", "asm.sp")).read()
    blk = src[src.index("const EVEX_TABLE2"):]
    blk = blk[:blk.index("]")]
    ents = re.findall(r'"([a-z0-9_]+) (-|66|f2|f3) ([1-6]) ([0-9a-f]{2}) ([01]) (\w+) (\w+)"', blk)
    # the FMA families are generated by setup_evex, not listed
    for fo in ("madd", "msub", "nmadd", "nmsub"):
        for o in ("132", "213", "231"):
            ents.append((f"vf{fo}{o}ph", "66", "6", "00", "0", "rvm", "fvh"))
            ents.append((f"vf{fo}{o}sh", "66", "6", "00", "0", "rvm", "t1h"))
    for fo in ("maddsub", "msubadd"):
        for o in ("132", "213", "231"):
            ents.append((f"vf{fo}{o}ph", "66", "6", "00", "0", "rvm", "fvh"))
    return ents

NARROW = {"vcvtdq2ph", "vcvtudq2ph", "vcvtqq2ph", "vcvtuqq2ph", "vcvtpd2ph", "vcvtps2phx"}
SZ = {"zmm": "zword", "ymm": "yword", "xmm": "oword"}
VB = {"zmm": 64, "ymm": 32, "xmm": 16}
DN = {"zmm": "ymm", "ymm": "xmm", "xmm": "xmm"}
QN = {"zmm": "xmm", "ymm": "xmm", "xmm": "xmm"}

def ext_corpus():
    """(line, oracle): down-converts and BF16 are checked against nasm, AVX512-FP16 against GNU as (nasm 2.16 gets scalar disp8*N wrong and rejects some forms)"""
    L = []
    mems = ["[rax]", "[rax+64]", "[rax+128]", "[rsp+0x1000]", "[rax+rcx*4+0x40]", "[r13-0x80]"]
    smems = ["[rax]", "[rax+2]", "[rax+254]", "[rax+256]", "[rax-256]", "[rax-258]", "[rsp+0x100]", "[rax+rcx*4+0x40]", "[r9+0x7e]", "[rax+4]", "[rax+8]"]
    for name, pre, mp, opc, w, form, tup in ext_entries():
        n = name
        if n.startswith("vmovw_"):
            continue
        if tup in ("dh", "dq", "do"):
            dst = DN if tup == "dh" else QN
            for sz in ("zmm", "ymm", "xmm"):
                d = dst[sz]
                L += [(f"{n} {d}1, {sz}2", "nasm"), (f"{n} {d}1{{k1}}, {sz}2", "nasm"), (f"{n} {d}1{{k2}}{{z}}, {sz}2", "nasm"), (f"{n} {d}17, {sz}30", "nasm"), (f"{n} {d}9{{k7}}{{z}}, {sz}20", "nasm")]
                for m in mems + ["[rax+16]", "[rax+32]", "[rax+8]", "[rax+4]", "[rax+2]"]:
                    L += [(f"{n} {m}, {sz}1", "nasm"), (f"{n} {m}{{k1}}, {sz}2", "nasm"), (f"{n} {m}, {sz}29", "nasm")]
            continue
        if mp == "2":     # BF16
            for sz in ("zmm", "ymm", "xmm"):
                cnt = VB[sz] // 4
                if form == "rm":
                    dd = DN[sz]
                    o = "gas" if sz == "xmm" else "nasm"    # nasm 2.16 puts the destination in EVEX.vvvv for an xmm source
                    L += [(f"{n} {dd}1, {sz}2", o), (f"{n} {dd}1{{k1}}{{z}}, {sz}2", o), (f"{n} {dd}17, {sz}18", o), (f"{n} {dd}1, {sz}30", o)]
                    L += [(f"{n} {dd}1, {SZ[sz]} {m}", o) for m in mems]
                    L += [(f"{n} {dd}1{{k2}}, {SZ[sz]} {m}", o) for m in mems]
                    L += [(f"{n} {dd}1, [rax]{{1to{cnt}}}", o), (f"{n} {dd}1{{k1}}, [rax+4]{{1to{cnt}}}", o)]
                else:
                    a, b, c = f"{sz}1", f"{sz}2", f"{sz}3"
                    L += [(f"{n} {a}, {b}, {c}", "nasm"), (f"{n} {a}{{k1}}, {b}, {c}", "nasm"), (f"{n} {a}{{k2}}{{z}}, {b}, {c}", "nasm"), (f"{n} {sz}17, {sz}18, {sz}30", "nasm")]
                    L += [(f"{n} {a}, {b}, {m}", "nasm") for m in mems] + [(f"{n} {a}{{k3}}, {b}, {m}", "nasm") for m in mems]
                    L += [(f"{n} {a}, {b}, [rax]{{1to{cnt}}}", "nasm"), (f"{n} {a}{{k1}}, {b}, [rax+4]{{1to{cnt}}}", "nasm")]
            continue
        # AVX512-FP16: oracle gas
        scalar = tup == "t1h" or (tup == "t1s" and form in ("rvm", "rvm_g"))
        sizes = ["xmm"] if scalar else ["zmm", "ymm", "xmm"]
        for sz in sizes:
            a, b, c = f"{sz}1", f"{sz}2", f"{sz}3"
            hi = f"{sz}17", f"{sz}18", f"{sz}30"
            if n in NARROW:
                el = 8 if n in ("vcvtqq2ph", "vcvtuqq2ph", "vcvtpd2ph") else 4
                da = QN[sz] if el == 8 else DN[sz]
                cnt = VB[sz] // el
                L += [(f"{n} {da}1, {sz}2", "gas"), (f"{n} {da}1{{k1}}{{z}}, {sz}2", "gas"), (f"{n} {da}17, {sz}30", "gas")]
                L += [(f"{n} {da}1, {SZ[sz]} {m}", "gas") for m in mems] + [(f"{n} {da}1{{k2}}, [rax+{el}]{{1to{cnt}}}", "gas"), (f"{n} {da}1, [rax]{{1to{cnt}}}", "gas")]
                if sz == "zmm":
                    L += [(f"{n} {da}1, {sz}2, {{rn-sae}}", "gas"), (f"{n} {da}1{{k1}}, {sz}2, {{rz-sae}}", "gas")]
                continue
            if tup in ("hvh", "qvh"):
                sa = (DN if tup == "hvh" else QN)[sz]
                el = 4 if n in ("vcvtph2dq", "vcvtph2udq", "vcvttph2dq", "vcvttph2udq", "vcvtph2psx") else 8
                L += [(f"{n} {a}, {sa}2", "gas"), (f"{n} {a}{{k1}}{{z}}, {sa}2", "gas"), (f"{n} {hi[0]}, {sa}30", "gas")]
                L += [(f"{n} {a}, {m}", "gas") for m in mems] + [(f"{n} {a}{{k2}}, [rax+2]{{1to{VB[sz] // el}}}", "gas")]
                if sz == "zmm":
                    L += [(f"{n} {a}, {sa}2, {{sae}}", "gas")]
                continue
            if form == "rvm" or form == "rvmi":
                ii = ", 5" if form == "rvmi" else ""
                L += [(f"{n} {a}, {b}, {c}{ii}", "gas"), (f"{n} {a}{{k1}}, {b}, {c}{ii}", "gas"), (f"{n} {a}{{k2}}{{z}}, {b}, {c}{ii}", "gas"), (f"{n} {hi[0]}, {hi[1]}, {hi[2]}{ii}", "gas")]
                for m in (smems if scalar else mems):
                    L += [(f"{n} {a}, {b}, {m}{ii}", "gas"), (f"{n} {a}{{k3}}, {b}, {m}{ii}", "gas")]
                if tup == "fvh":
                    L += [(f"{n} {a}, {b}, [rax]{{1to{VB[sz] // 2}}}{ii}", "gas"), (f"{n} {a}{{k1}}, {b}, [rax+2]{{1to{VB[sz] // 2}}}{ii}", "gas")]
                if tup == "fv":
                    L += [(f"{n} {a}, {b}, [rax]{{1to{VB[sz] // 4}}}{ii}", "gas"), (f"{n} {a}{{k1}}, {b}, [rax+4]{{1to{VB[sz] // 4}}}{ii}", "gas")]
                if sz == "zmm" or scalar:
                    s2 = "xmm" if scalar else "zmm"
                    if not ii:
                        L += [(f"{n} {s2}1, {s2}2, {s2}3, {{rn-sae}}", "gas"), (f"{n} {s2}1{{k1}}, {s2}2, {s2}3, {{rz-sae}}", "gas"), (f"{n} {s2}1, {s2}2, {s2}3, {{ru-sae}}", "gas"), (f"{n} {s2}1, {s2}2, {s2}3, {{sae}}", "gas")]
                    else:
                        L += [(f"{n} {s2}1, {s2}2, {s2}3, {{sae}}, 5", "gas")]
            elif n.startswith("vfpclass"):
                L += [(f"{n} k1, {b}, 5", "gas"), (f"{n} k2{{k3}}, {hi[1]}, 3", "gas")]
                if scalar:
                    L += [(f"{n} k1, word [{m[1:]}, 5", "gas") for m in smems]
                else:
                    L += [(f"{n} k1, {SZ[sz]} {m}, 5", "gas") for m in mems] + [(f"{n} k1, [rax]{{1to{VB[sz] // 2}}}, 5", "gas")]
            elif form == "rm" or form == "rmi":
                ii = ", 5" if form == "rmi" else ""
                L += [(f"{n} {a}, {b}{ii}", "gas"), (f"{n} {a}{{k1}}{{z}}, {b}{ii}", "gas"), (f"{n} {hi[0]}, {hi[1]}{ii}", "gas")]
                for m in (smems if scalar else mems):
                    L += [(f"{n} {a}, {m}{ii}", "gas"), (f"{n} {a}{{k2}}, {m}{ii}", "gas")]
                if tup == "fvh":
                    L += [(f"{n} {a}, [rax]{{1to{VB[sz] // 2}}}{ii}", "gas")]
                if sz == "zmm":
                    L += [(f"{n} {a}, {b}, {{sae}}{ii}", "gas")]
            elif form == "rvmi_k":
                s2 = "xmm" if scalar else "zmm"
                L += [(f"{n} k1, {a}, {c}, 5", "gas"), (f"{n} k2{{k3}}, {a}, {c}, 7", "gas")] + [(f"{n} k1, {a}, {m}, 5", "gas") for m in (smems if scalar else mems)]
                if tup == "fvh":
                    L += [(f"{n} k1, {a}, [rax]{{1to{VB[sz] // 2}}}, 5", "gas")]
                if sz == "zmm" or scalar:
                    L += [(f"{n} k1, {s2}1, {s2}2, {{sae}}, 5", "gas")]
            elif form == "rvm_g":
                L += [(f"{n} xmm1, xmm2, eax", "gas"), (f"{n} xmm1, xmm2, rax", "gas"), (f"{n} xmm1, xmm2, r9d", "gas"), (f"{n} xmm17, xmm18, r10", "gas"),
                      (f"{n} xmm1, xmm2, dword [rax]", "gas"), (f"{n} xmm1, xmm2, qword [rax+8]", "gas"), (f"{n} xmm1, xmm2, dword [rax+4]", "gas"), (f"{n} xmm1, xmm2, rax, {{rn-sae}}", "gas"), (f"{n} xmm1, xmm2, eax, {{rz-sae}}", "gas")]
            elif form == "rm_g":
                L += [(f"{n} eax, xmm1", "gas"), (f"{n} rax, xmm1", "gas"), (f"{n} r9d, xmm20", "gas"), (f"{n} r10, xmm2", "gas"), (f"{n} eax, word [rax]", "gas"), (f"{n} eax, word [rax+2]", "gas"), (f"{n} rax, word [rax+254]", "gas"),
                      (f"{n} eax, xmm1, {{sae}}", "gas")]
            elif form == "rm" and scalar:
                pass
    L += [("vmovsh xmm1, xmm2, xmm3", "gas"), ("vmovsh xmm1{k1}{z}, xmm2, xmm3", "gas"), ("vmovsh xmm1, [rax]", "gas"), ("vmovsh xmm1{k1}{z}, [rax+2]", "gas"), ("vmovsh [rax+4], xmm1", "gas"), ("vmovsh [rax+254]{k2}, xmm20", "gas"),
          ("vmovsh xmm17, [rax+256]", "gas"), ("vmovw xmm1, eax", "gas"), ("vmovw xmm1, [rax]", "gas"), ("vmovw xmm17, r9d", "gas"), ("vmovw eax, xmm1", "gas"), ("vmovw [rax+2], xmm1", "gas"), ("vmovw [rax+254], xmm20", "gas"), ("vmovw r10d, xmm30", "gas"),
          ("vmovw xmm1, word [rax+2]", "gas"), ("vmovw word [rax], xmm1", "gas")]
    return L

GASKW = [("zword", "zmmword ptr"), ("yword", "ymmword ptr"), ("oword", "xmmword ptr"), ("qword", "qword ptr"), ("dword", "dword ptr"), ("word", "word ptr")]
def gas_one(line, wd, idx):
    for a, b in GASKW:
        line = re.sub(r"\b" + a + r" \[", b + " [", line)
    base = os.path.join(wd, f"g{idx}")
    open(base + ".s", "w").write(".intel_syntax noprefix\n" + line + "\n")
    r = subprocess.run(["as", "--64", "-o", base + ".o", base + ".s"], capture_output=True, text=True)
    if r.returncode != 0:
        return "ERR"
    subprocess.run(["objcopy", "-O", "binary", "-j", ".text", base + ".o", base + ".bin"], capture_output=True)
    return open(base + ".bin", "rb").read().hex()

def gas_lines(lines, wd):
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(8) as ex:
        return list(ex.map(lambda t: gas_one(t[1], wd, t[0]), enumerate(lines)))

def check_ext(bits, verbose):
    """down-converts / BF16 vs nasm, AVX512-FP16 vs GNU as; returns the number of differences"""
    if bits != 64:
        return 0
    items = list(dict.fromkeys(ext_corpus()))
    lines = [l for l, _ in items]
    bad = 0
    with tempfile.TemporaryDirectory() as wd:
        nl = nasm_lines(bits, lines, wd)
        sl = sprint_lines(bits, lines, wd)
        gl = gas_lines(lines, wd)
    cnt = {"nasm": [0, 0, 0], "gas": [0, 0, 0]}
    nasm_agree = 0
    for i, (l, orc) in enumerate(items):
        ref = nl[i] if orc == "nasm" else gl[i]
        s = sl[i] if i < len(sl) else "?"
        if ref == "ERR":
            cnt[orc][2] += 1
            if verbose and not s.startswith("ERR"):
                print(f"[ext] {orc} rejects, sprint accepts: {l} -> {s}")
            continue
        if s == ref:
            cnt[orc][0] += 1
            if orc == "gas" and nl[i] == s:
                nasm_agree += 1
        else:
            cnt[orc][1] += 1
            bad += 1
            if cnt[orc][1] <= 40:
                print(f"[ext {orc}] {l!r}: {orc} {ref}  sprint {s}")
    for orc in cnt:
        print(f"ext/{orc}: {cnt[orc][0]} identical, {cnt[orc][1]} different, {cnt[orc][2]} rejected by {orc}" + (f" ({nasm_agree} also identical to nasm)" if orc == "gas" else ""))
    return bad

def label_corpus(bits):
    return [f"""bits {bits}
org 0x100
start: jmp fwd
back: nop
  jne back
  jne fwd
  call back
  call fwd
  jmp short back
  jmp back
  loop back
fwd: mov ax, fwd
  times 200 nop
  jmp back
  je back
  mov bx, [fwd]
  cmp ax, fwd
  add ax, fwd + 4
end:
  jmp start
  jmp $
  times 510-($-$$) db 0
  dw 0xaa55
"""]

def nasm_lines(bits, lines, workdir):
    src = os.path.join(workdir, "c.asm")
    lst = os.path.join(workdir, "c.lst")
    with open(src, "w") as f:
        f.write(f"bits {bits}\n")
        for l in lines:
            f.write(l + "\n")
    # nasm stops at errors; retry line by line when the whole file fails
    r = subprocess.run(["nasm", "-f", "bin", src, "-o", os.path.join(workdir, "c.bin"), "-l", lst], capture_output=True, text=True)
    res = {}
    if r.returncode != 0:
        for i, l in enumerate(lines):
            with open(src, "w") as f:
                f.write(f"bits {bits}\n{l}\n")
            r1 = subprocess.run(["nasm", "-f", "bin", src, "-o", os.path.join(workdir, "c.bin")], capture_output=True, text=True)
            if r1.returncode == 0:
                res[i] = open(os.path.join(workdir, "c.bin"), "rb").read().hex()
            else:
                res[i] = "ERR"
        return res
    # parse the listing: lines "     N OFFSET HEXBYTES   source"
    prev_end = 0
    for ln in open(lst).read().split("\n"):
        m = re.match(r"\s*(\d+)\s+([0-9A-F]{8})\s+([0-9A-F]+)(-?)\s", ln)
        if m:
            n = int(m.group(1)) - 2   # line 1 is the bits directive (listing counts from 1)
            if 0 <= n < len(lines):
                res[n] = res.get(n, "") + m.group(3).lower()
    for i in range(len(lines)):
        res.setdefault(i, "")
    return res

def sprint_lines(bits, lines, workdir):
    p = os.path.join(workdir, "s.asm")
    open(p, "w").write("\n".join(lines) + "\n")
    r = subprocess.run([os.path.join(ROOT, "build/sprint"), "run", "--allow-read=" + workdir, os.path.join(ROOT, "tools/asm/lines.sp"), str(bits), p],
                       capture_output=True, text=True)
    out = r.stdout.split("\n")
    if r.returncode != 0:
        print("sprint failed:", r.stderr[:400])
    return out

def whole_programs():
    """Whole-file comparison on label-heavy programs (multi-pass sizing of jumps)."""
    bad = 0
    for bits in (16, 32, 64):
        for k, src in enumerate(label_corpus(bits)):
            with tempfile.TemporaryDirectory() as wd:
                a = os.path.join(wd, "p.asm")
                open(a, "w").write(src)
                r = subprocess.run(["nasm", "-f", "bin", a, "-o", os.path.join(wd, "n.bin")], capture_output=True, text=True)
                if r.returncode != 0:
                    print(f"whole[{bits}.{k}]: nasm failed: {r.stderr[:200]}")
                    continue
                r = subprocess.run([os.path.join(ROOT, "build/sprint"), "run", f"--allow-read={wd}", f"--allow-write={wd}", os.path.join(ROOT, "tools/asm/asm.sp"),
                                    "--bits", str(bits), a, os.path.join(wd, "s.bin")], capture_output=True, text=True)
                nb = open(os.path.join(wd, "n.bin"), "rb").read()
                try:
                    sb = open(os.path.join(wd, "s.bin"), "rb").read()
                except OSError:
                    print(f"whole[{bits}.{k}]: sprint failed: {r.stderr[:300]}")
                    bad += 1
                    continue
                if nb == sb:
                    print(f"whole[{bits}.{k}]: identical ({len(nb)} bytes)")
                else:
                    bad += 1
                    n = next((i for i in range(min(len(nb), len(sb))) if nb[i] != sb[i]), min(len(nb), len(sb)))
                    print(f"whole[{bits}.{k}]: DIFFER at byte {n}: nasm {nb[n:n+8].hex()} sprint {sb[n:n+8].hex()} (sizes {len(nb)} / {len(sb)})")
    return bad

OBJ_ASM = """bits 64
global asm_sum:function
global counter:data
global table
extern c_square
extern c_total
section .text
asm_sum:
    push rbx
    mov rbx, rsi
    call c_square
    add rax, rbx
    mov rcx, c_total_ptr
    mov rcx, [rcx]
    mov rcx, [rcx]
    add rax, rcx
    mov edx, [counter]
    inc edx
    mov [counter], edx
    mov rsi, table
    add rax, [rsi+8]
    cmp rax, 0
    jne .done
    jmp far_label
.done:
    pop rbx
    ret
far_label:
    xor eax, eax
    ret
section .data
counter: dd 0
align 8
table: dq 10, 20, 30
c_total_ptr: dq c_total
tab2: dd far_label, counter
section .rodata
msg: db "obj ok", 10, 0
section .bss
scratch: resq 4
"""
OBJ_C = """#include <stdio.h>
long c_total = 1000;
long c_square(long x) { return x * x; }
extern long asm_sum(long, long);
extern int counter;
extern long table[];
int main(void) { long a = asm_sum(7, 5); long b = asm_sum(2, 1); printf("%ld %ld %d %ld\\n", a, b, counter, table[2]); return 0; }
"""

def check_obj():
    """elf_object: assemble, link with cc (-no-pie) and with ld -r, run the program"""
    with tempfile.TemporaryDirectory() as wd:
        a, c, o, b = (os.path.join(wd, n) for n in ("o.asm", "m.c", "o.o", "m.bin"))
        open(a, "w").write(OBJ_ASM)
        open(c, "w").write(OBJ_C)
        r = subprocess.run([os.path.join(ROOT, "build/sprint"), "run", f"--allow-read={wd}", f"--allow-write={wd}", os.path.join(ROOT, "tools/asm/asm.sp"), "--obj", a, o], capture_output=True, text=True)
        if r.returncode != 0:
            print("obj: sprint failed:", r.stderr[:300])
            return 1
        for cmd in (["cc", "-no-pie", c, o, "-o", b], ["ld", "-r", o, "-o", os.path.join(wd, "r.o")]):
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode != 0:
                print("obj: link failed:", " ".join(cmd[:2]), r.stderr[:300])
                return 1
        r = subprocess.run([b], capture_output=True, text=True)
        want = "1074 1025 2 30\n"
        if r.stdout != want:
            print(f"obj: run gave {r.stdout!r}, wanted {want!r}")
            return 1
    print("obj: linked with cc -no-pie and ld -r, ran: ok")
    return 0

def main():
    verbose = "-v" in sys.argv
    modes = [int(a) for a in sys.argv[1:] if a.isdigit()] or [16, 32, 64]
    if "obj" in sys.argv:
        sys.exit(check_obj())
    if "ext" in sys.argv:
        sys.exit(1 if check_ext(64, verbose) else 0)
    bad_total = 0
    for bits in modes:
        lines = list(dict.fromkeys(corpus(bits)))
        with tempfile.TemporaryDirectory() as wd:
            nl = nasm_lines(bits, lines, wd)
            sl = sprint_lines(bits, lines, wd)
        diff = same = skipped = 0
        shown = 0
        for i, l in enumerate(lines):
            n = nl[i]
            s = sl[i] if i < len(sl) else "?"
            if n == "ERR":
                skipped += 1
                if not s.startswith("ERR") and verbose:
                    print(f"[{bits}] nasm rejects, sprint accepts: {l} -> {s}")
                continue
            if s == n:
                same += 1
            else:
                diff += 1
                if shown < 60:
                    print(f"[{bits}] {l!r}: nasm {n}  sprint {s}")
                    shown += 1
        print(f"bits {bits}: {same} identical, {diff} different, {skipped} rejected by nasm (of {len(lines)})")
        bad_total += diff
    bad_total += check_ext(64, verbose) if 64 in modes else 0
    bad_total += check_obj()
    bad_total += whole_programs()
    sys.exit(1 if bad_total else 0)

main()
