"""NEON (Advanced SIMD) corpus for check_a64.py."""
A = ["8b", "16b", "4h", "8h", "2s", "4s", "2d"]
A_NO_D = ["8b", "16b", "4h", "8h", "2s", "4s"]
A_FP = ["2s", "4s", "2d"]

def v(n, a):
    return f"v{n}.{a}"

def fam_n3():
    L = []
    ints = "add sub cmeq cmtst cmgt cmge cmhi cmhs sshl ushl srshl urshl sqshl uqshl sqrshl uqrshl sqadd uqadd sqsub uqsub addp".split()
    nod = "mul mla mls smax smin umax umin sabd uabd saba uaba shadd uhadd srhadd urhadd shsub uhsub smaxp umaxp sminp uminp".split()
    for op in ints:
        for a in A + ["1d"]:
            L.append(f"{op} {v(0,a)}, {v(1,a)}, {v(2,a)}")
    for op in nod:
        for a in A + ["1d"]:
            L.append(f"{op} {v(3,a)}, {v(31,a)}, {v(17,a)}")
    for op in ["sqdmulh", "sqrdmulh"]:
        for a in A:
            L.append(f"{op} {v(0,a)}, {v(1,a)}, {v(2,a)}")
    for a in A:
        L.append(f"pmul {v(0,a)}, {v(1,a)}, {v(2,a)}")
    for op in "and bic orr orn eor bsl bit bif".split():
        for a in ["8b", "16b", "4h", "4s"]:
            L.append(f"{op} {v(0,a)}, {v(1,a)}, {v(2,a)}")
    L.append("mov v0.16b, v1.16b")
    L.append("mov v0.8b, v31.8b")
    L.append("mov v0.4s, v1.4s")
    fp = "fmaxnm fminnm fmla fmls fadd fsub fmulx fcmeq fmax fmin frecps frsqrts fmaxnmp fminnmp faddp fabd fmul fcmge facge fmaxp fminp fdiv fcmgt facgt".split()
    for op in fp:
        for a in A_FP + ["1d", "8b"]:
            L.append(f"{op} {v(0,a)}, {v(1,a)}, {v(2,a)}")
    L.append("add v0.4s, v1.2s, v2.4s")
    return L

def fam_n2():
    L = []
    ints = "rev64 rev32 rev16 saddlp uaddlp suqadd usqadd cls clz cnt sadalp uadalp sqabs sqneg abs neg not mvn rbit".split()
    for op in ints:
        for a in A + ["1d"]:
            L.append(f"{op} {v(0,a)}, {v(1,a)}")
    for op in ["cmgt", "cmge", "cmeq", "cmle", "cmlt"]:
        for a in A:
            L.append(f"{op} {v(0,a)}, {v(1,a)}, #0")
    for op in ["fcmgt", "fcmge", "fcmeq", "fcmle", "fcmlt"]:
        for a in A_FP:
            L.append(f"{op} {v(0,a)}, {v(1,a)}, #0.0")
            L.append(f"{op} {v(0,a)}, {v(1,a)}, #0")
    fp = "fabs fneg fsqrt frecpe frsqrte frintn frintm frintp frintz frinta frintx frinti fcvtns fcvtms fcvtas scvtf fcvtps fcvtzs fcvtnu fcvtmu fcvtau ucvtf fcvtpu fcvtzu".split()
    for op in fp:
        for a in A_FP + ["8b"]:
            L.append(f"{op} {v(0,a)}, {v(1,a)}")
    for a, b in [("8b", "8h"), ("4h", "4s"), ("2s", "2d")]:
        for op in ["xtn", "sqxtn", "uqxtn", "sqxtun"]:
            L.append(f"{op} {v(0,a)}, {v(1,b)}")
        L.append(f"fcvtl {v(0,b)}, {v(1,a)}") if a != "8b" else None
    for a, b in [("16b", "8h"), ("8h", "4s"), ("4s", "2d")]:
        for op in ["xtn2", "sqxtn2", "uqxtn2", "sqxtun2"]:
            L.append(f"{op} {v(0,a)}, {v(1,b)}")
    L += ["fcvtn v0.4h, v1.4s", "fcvtn v0.2s, v1.2d", "fcvtn2 v0.4s, v1.2d", "fcvtl v0.2d, v1.2s", "fcvtl2 v0.2d, v1.4s", "fcvtl v0.4s, v1.4h"]
    for a, b in [("8b", "8h"), ("4h", "4s"), ("2s", "2d")]:
        for op in ["sxtl", "uxtl"]:
            L.append(f"{op} {v(0,b)}, {v(1,a)}")
    for a, b in [("16b", "8h"), ("8h", "4s"), ("4s", "2d")]:
        for op in ["sxtl2", "uxtl2"]:
            L.append(f"{op} {v(0,b)}, {v(1,a)}")
    return L

def fam_nshift():
    L = []
    for op in "sshr ssra srshr srsra ushr usra urshr ursra sri".split():
        for a, e in [("8b", 8), ("16b", 8), ("4h", 16), ("8h", 16), ("2s", 32), ("4s", 32), ("2d", 64)]:
            for s in (1, e // 2, e):
                L.append(f"{op} {v(0,a)}, {v(1,a)}, #{s}")
        L.append(f"{op} v0.4s, v1.4s, #0")
        L.append(f"{op} v0.4s, v1.4s, #33")
    for op in "shl sli sqshl uqshl sqshlu".split():
        for a, e in [("8b", 8), ("16b", 8), ("4h", 16), ("8h", 16), ("2s", 32), ("4s", 32), ("2d", 64)]:
            for s in (0, e // 2, e - 1):
                L.append(f"{op} {v(0,a)}, {v(1,a)}, #{s}")
        L.append(f"{op} v0.4s, v1.4s, #32")
    for a, b, e in [("8b", "8h", 8), ("4h", "4s", 16), ("2s", "2d", 32)]:
        for op in ["sshll", "ushll"]:
            for s in (0, 1, e - 1):
                L.append(f"{op} {v(0,b)}, {v(1,a)}, #{s}")
        L.append(f"shll {v(0,b)}, {v(1,a)}, #{e}")
        for op in ["shrn", "rshrn"]:
            for s in (1, e // 2, e):
                L.append(f"{op} {v(0,a)}, {v(1,b)}, #{s}")
    for a, b, e in [("16b", "8h", 8), ("8h", "4s", 16), ("4s", "2d", 32)]:
        for op in ["sshll2", "ushll2"]:
            L.append(f"{op} {v(0,b)}, {v(1,a)}, #{e-1}")
        L.append(f"shll2 {v(0,b)}, {v(1,a)}, #{e}")
        for op in ["shrn2", "rshrn2"]:
            L.append(f"{op} {v(0,a)}, {v(1,b)}, #{e}")
    return L

def fam_nwide():
    L = []
    ops = "saddl saddw ssubl ssubw addhn sabal subhn sabdl smlal smlsl smull uaddl uaddw usubl usubw raddhn uabal rsubhn uabdl umlal umlsl umull".split()
    for op in ops:
        for a, b in [("8b", "8h"), ("4h", "4s"), ("2s", "2d")]:
            if op.endswith("hn"):
                L.append(f"{op} {v(0,a)}, {v(1,b)}, {v(2,b)}")
            elif op in ("saddw", "ssubw", "uaddw", "usubw"):
                L.append(f"{op} {v(0,b)}, {v(1,b)}, {v(2,a)}")
            else:
                L.append(f"{op} {v(0,b)}, {v(1,a)}, {v(2,a)}")
        for a, b in [("16b", "8h"), ("8h", "4s"), ("4s", "2d")]:
            if op.endswith("hn"):
                L.append(f"{op}2 {v(0,a)}, {v(1,b)}, {v(2,b)}")
            elif op in ("saddw", "ssubw", "uaddw", "usubw"):
                L.append(f"{op}2 {v(0,b)}, {v(1,b)}, {v(2,a)}")
            else:
                L.append(f"{op}2 {v(0,b)}, {v(1,a)}, {v(2,a)}")
    L += ["pmull v0.8h, v1.8b, v2.8b", "pmull2 v0.8h, v1.16b, v2.16b", "pmull v0.1q, v1.1d, v2.1d", "pmull2 v0.1q, v1.2d, v2.2d",
          "smull v0.8h, v1.8b, v2.16b", "smull v0.4s, v1.4s, v2.4s"]
    return L

def fam_nelem():
    L = []
    for op in ["mul", "mla", "mls", "sqdmulh", "sqrdmulh"]:
        for a, e, n in [("4h", "h", 8), ("8h", "h", 8), ("2s", "s", 4), ("4s", "s", 4)]:
            for i in range(n):
                L.append(f"{op} {v(0,a)}, {v(1,a)}, v{2 if e=='h' else 17}.{e}[{i}]")
        L.append("%s v0.4h, v1.4h, v16.h[0]" % op)
    for op in ["fmla", "fmls", "fmul", "fmulx"]:
        for a, e, n in [("2s", "s", 4), ("4s", "s", 4), ("2d", "d", 2)]:
            for i in range(n):
                L.append(f"{op} {v(0,a)}, {v(1,a)}, v{3 if i % 2 else 29}.{e}[{i}]")
        L.append(f"{op} v0.2d, v1.2d, v2.d[2]")
    return L

def fam_nperm():
    L = []
    for op in "zip1 zip2 uzp1 uzp2 trn1 trn2".split():
        for a in A + ["1d"]:
            L.append(f"{op} {v(0,a)}, {v(1,a)}, {v(2,a)}")
    for i in (0, 1, 7, 8, 15, 16):
        if i < 16:
            L.append(f"ext v0.16b, v1.16b, v2.16b, #{i}")
        if i < 8:
            L.append(f"ext v0.8b, v1.8b, v2.8b, #{i}")
    L.append("ext v0.4s, v1.4s, v2.4s, #1")
    for n in (1, 2, 3, 4):
        for op in ("tbl", "tbx"):
            for a in ("8b", "16b"):
                regs = ", ".join(f"v{(30 + k) % 32}.16b" for k in range(n))
                L.append(f"{op} v0.{a}, {{{regs}}}, v5.{a}")
    L.append("tbl v0.16b, {v1.16b-v3.16b}, v5.16b")
    L.append("tbl v0.16b, {v1.16b, v3.16b}, v5.16b")
    return L

def fam_ncopy():
    L = []
    for a, e, n in [("8b", "b", 16), ("16b", "b", 16), ("4h", "h", 8), ("8h", "h", 8), ("2s", "s", 4), ("4s", "s", 4), ("2d", "d", 2)]:
        for i in range(n):
            L.append(f"dup {v(0,a)}, v1.{e}[{i}]")
        w = "x1" if e == "d" else "w1"
        L.append(f"dup {v(0,a)}, {w}")
        L.append(f"dup {v(0,a)}, {'w1' if e == 'd' else 'x1'}")
    for e, n in (("b", 16), ("h", 8), ("s", 4), ("d", 2)):
        w = "x1" if e == "d" else "w1"
        for i in range(n):
            L.append(f"ins v0.{e}[{i}], {w}")
            L.append(f"mov v0.{e}[{i}], {w}")
            L.append(f"ins v0.{e}[{i}], v7.{e}[{(i * 3) % n}]")
            L.append(f"mov v0.{e}[{i}], v7.{e}[{(i * 3) % n}]")
            L.append(f"umov {w}, v3.{e}[{i}]")
            L.append(f"mov {w}, v3.{e}[{i}]")
            if e != "d":
                L.append(f"smov x2, v3.{e}[{i}]")
                if e != "s":
                    L.append(f"smov w2, v3.{e}[{i}]")
        L.append(f"ins v0.{e}[{n}], {w}")
    for e, bits, n in (("b", "b", 16), ("h", "h", 8), ("s", "s", 4), ("d", "d", 2)):
        for i in range(n):
            L.append(f"mov {bits}0, v1.{e}[{i}]")
            L.append(f"dup {bits}0, v1.{e}[{i}]")
    return L

def fam_nimm():
    L = []
    for op in ("movi", "mvni"):
        for a in ("2s", "4s"):
            for sh in (0, 8, 16, 24):
                L.append(f"{op} v0.{a}, #0x5a, lsl #{sh}")
            L.append(f"{op} v0.{a}, #0xff, msl #8")
            L.append(f"{op} v0.{a}, #1, msl #16")
            L.append(f"{op} v0.{a}, #1")
            L.append(f"{op} v0.{a}, #256")
        for a in ("4h", "8h"):
            for sh in (0, 8):
                L.append(f"{op} v0.{a}, #0xa5, lsl #{sh}")
            L.append(f"{op} v0.{a}, #3, lsl #16")
        for a in ("8b", "16b"):
            L.append(f"{op} v0.{a}, #0xa5")
    L += ["movi v0.2d, #0xff00ff00ff00ff00", "movi v0.2d, #0", "movi v0.2d, #0xffffffffffffffff", "movi d3, #0xff0000ff00ff00ff", "movi v0.2d, #1",
          "movi v0.1d, #0xff", "mvni v0.16b, #1"]
    for op in ("orr", "bic"):
        for a in ("2s", "4s"):
            for sh in (0, 8, 16, 24):
                L.append(f"{op} v0.{a}, #0x5a, lsl #{sh}")
            L.append(f"{op} v0.{a}, #7")
        for a in ("4h", "8h"):
            L.append(f"{op} v0.{a}, #0x5a")
            L.append(f"{op} v0.{a}, #0x5a, lsl #8")
    for imm in ("1.0", "0.5", "-2.0", "31.0", "0.125", "-0.25", "3.0", "20.0", "0.0", "1.03"):
        L.append(f"fmov v0.4s, #{imm}")
        L.append(f"fmov v0.2s, #{imm}")
        L.append(f"fmov v0.2d, #{imm}")
    L += ["fmov v1.d[1], x3", "fmov x3, v1.d[1]"]
    return L

def fam_nacross():
    L = []
    for op in "addv smaxv sminv umaxv uminv".split():
        for a, d in [("8b", "b"), ("16b", "b"), ("4h", "h"), ("8h", "h"), ("4s", "s"), ("2s", "s"), ("2d", "d")]:
            L.append(f"{op} {d}0, {v(1,a)}")
    for op in ("saddlv", "uaddlv"):
        for a, d in [("8b", "h"), ("16b", "h"), ("4h", "s"), ("8h", "s"), ("4s", "d"), ("2s", "d")]:
            L.append(f"{op} {d}0, {v(1,a)}")
    L += ["addp d0, v1.2d", "faddp s0, v1.2s", "faddp d0, v1.2d", "faddp s0, v1.4s", "addp d0, v1.4s"]
    L += ["sdot v0.4s, v1.16b, v2.16b", "udot v0.2s, v1.8b, v2.8b", "sdot v0.4s, v1.16b, v2.4b[1]", "udot v0.2s, v1.8b, v2.4b[3]", "udot v0.4s, v1.8b, v2.8b"]
    return L

def fam_nldst():
    L = []
    arr = [("8b", 8), ("16b", 16), ("4h", 8), ("8h", 16), ("2s", 8), ("4s", 16), ("1d", 8), ("2d", 16)]
    for op in ("ld1", "st1"):
        for a, by in arr:
            for n in (1, 2, 3, 4):
                regs = ", ".join(f"v{(30 + k) % 32}.{a}" for k in range(n))
                L.append(f"{op} {{{regs}}}, [x0]")
                L.append(f"{op} {{{regs}}}, [sp]")
                L.append(f"{op} {{{regs}}}, [x1], #{by * n}")
                L.append(f"{op} {{{regs}}}, [x1], #{by * n + 1}")
                L.append(f"{op} {{{regs}}}, [x1], x2")
    for op in ("ld2", "ld3", "ld4", "st2", "st3", "st4"):
        n = int(op[2])
        for a, by in arr:
            regs = ", ".join(f"v{(30 + k) % 32}.{a}" for k in range(n))
            L.append(f"{op} {{{regs}}}, [x0]")
            L.append(f"{op} {{{regs}}}, [x1], #{by * n}")
            L.append(f"{op} {{{regs}}}, [x1], x2")
    for n in (1, 2, 3, 4):
        for a, e in [("8b", 1), ("16b", 1), ("4h", 2), ("8h", 2), ("2s", 4), ("4s", 4), ("1d", 8), ("2d", 8)]:
            regs = ", ".join(f"v{(5 + k) % 32}.{a}" for k in range(n))
            L.append(f"ld{n}r {{{regs}}}, [x0]")
            L.append(f"ld{n}r {{{regs}}}, [x0], #{n * e}")
            L.append(f"ld{n}r {{{regs}}}, [x0], x3")
    for n in (1, 2, 3, 4):
        for e, cnt, by in (("b", 16, 1), ("h", 8, 2), ("s", 4, 4), ("d", 2, 8)):
            for op in ("ld", "st"):
                for i in range(cnt):
                    regs = ", ".join(f"v{(5 + k) % 32}.{e}" for k in range(n))
                    L.append(f"{op}{n} {{{regs}}}[{i}], [x0]")
                    if i in (0, cnt - 1):
                        L.append(f"{op}{n} {{{regs}}}[{i}], [x0], #{n * by}")
                        L.append(f"{op}{n} {{{regs}}}[{i}], [x0], x4")
                L.append(f"{op}{n} {{{regs}}}[{cnt}], [x0]")
    L += ["ld1 {v0.4s, v2.4s}, [x0]", "ld1 {v0.4s, v1.2s}, [x0]", "ld1 {v0.4s}, [x0, #16]", "ld1 {v0.4s-v2.4s}, [x0]"]
    return L

NEON_FAMS = {"n3": fam_n3, "n2": fam_n2, "nshift": fam_nshift, "nwide": fam_nwide, "nelem": fam_nelem, "nperm": fam_nperm, "ncopy": fam_ncopy,
             "nimm": fam_nimm, "nacross": fam_nacross, "nldst": fam_nldst}
