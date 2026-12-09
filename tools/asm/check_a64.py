#!/usr/bin/env python3
"""Compares the Sprint AArch64 assembler (stdlib/asm_a64.sp) with LLVM's llvm-mc on a generated corpus.
usage: python3 tools/asm/check_a64.py [-v] [family ...]     (needs llvm-mc and build/sprint)"""
import subprocess, sys, os, tempfile, re, shutil

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MC = shutil.which("llvm-mc") or shutil.which("llvm-mc-18")
ATTR = "+v8.6a,+lse,+fp16,+crc,+crypto,+rcpc,+sve,+dotprod,+fullfp16,+rdm,+sha3,+sm4,+bf16,+i8mm"

X = ["x0", "x1", "x7", "x15", "x28", "x29", "x30", "xzr", "sp"]
W = ["w0", "w1", "w7", "w15", "w28", "w30", "wzr", "wsp"]
XN = ["x0", "x1", "x7", "x15", "x28", "x30", "xzr"]   # no sp
WN = ["w0", "w1", "w7", "w15", "w28", "w30", "wzr"]
SH = ["lsl", "lsr", "asr", "ror"]

def pairs(a, b):
    return [(x, y) for x in a for y in b]

def fam_addsub():
    L = []
    for op in ["add", "adds", "sub", "subs"]:
        for R, N in ((X, XN), (W, WN)):
            for d in R:
                for n in R:
                    L.append(f"{op} {d}, {n}, #5")
            L.append(f"{op} {R[0]}, {R[1]}, #4095")
            L.append(f"{op} {R[0]}, {R[1]}, #1, lsl #12")
            L.append(f"{op} {R[0]}, {R[1]}, #0, lsl #12")
            L.append(f"{op} {R[0]}, {R[1]}, #4096")
            L.append(f"{op} {R[0]}, {R[1]}, #4097")
            L.append(f"{op} {R[0]}, {R[1]}, #-1")
            for m in N:
                L.append(f"{op} {N[0]}, {N[1]}, {m}")
                for s in SH[:3]:
                    L.append(f"{op} {N[0]}, {N[1]}, {m}, {s} #3")
                L.append(f"{op} {N[0]}, {N[1]}, {m}, ror #3")
        for e in ["uxtb", "uxth", "uxtw", "sxtb", "sxth", "sxtw"]:
            L.append(f"{op} x0, x1, w2, {e}")
            L.append(f"{op} x0, x1, w2, {e} #2")
            L.append(f"{op} w0, w1, w2, {e} #4")
        L.append(f"{op} x0, x1, x2, uxtx #1")
        L.append(f"{op} x0, x1, x2, sxtx")
        L.append(f"{op} x0, sp, x2")
        L.append(f"{op} x0, sp, x2, lsl #3")
        L.append(f"{op} sp, x1, x2")
        L.append(f"{op} x0, x1, x2, lsl #63")
        L.append(f"{op} w0, w1, w2, lsl #32")
    for op in ["cmp", "cmn"]:
        for r in ["x0", "x5", "sp", "w3", "wsp"]:
            L.append(f"{op} {r}, #7")
            L.append(f"{op} {r}, #7, lsl #12")
        L.append(f"{op} x0, x1")
        L.append(f"{op} w0, w1, lsl #3")
        L.append(f"{op} x0, w1, sxtw")
        L.append(f"{op} sp, x1")
    for op in ["neg", "negs"]:
        L += [f"{op} x0, x1", f"{op} w0, w1", f"{op} x0, x1, lsl #2", f"{op} w2, w3, asr #5"]
    return L

def fam_logic():
    L = []
    imms = ["1", "0xff", "0xf0f0f0f0f0f0f0f0", "0x5555555555555555", "0x7fffffffffffffff", "0x8000000000000000", "0xffff0000ffff0000",
            "0x0000ffff0000ffff", "0x3", "0x6", "0xc0000000", "0x1000", "0xfffffffffffffffe", "0xfffe", "0x00ff00ff00ff00ff", "0x123", "0",
            "-1", "-2", "0x0f0f0f0f", "0xaaaaaaaa", "0x80000000"]
    for op in ["and", "ands", "orr", "eor"]:
        for i in imms:
            L.append(f"{op} x0, x1, #{i}")
            L.append(f"{op} w0, w1, #{i}")
        L.append(f"{op} sp, x1, #0xff" if op != "ands" else "ands x0, x1, #0xff")
        L.append(f"{op} x0, xzr, #0xff")
    for op in ["and", "ands", "orr", "eor", "bic", "bics", "orn", "eon"]:
        for d, n, m in [("x0", "x1", "x2"), ("w0", "w1", "w2"), ("x3", "xzr", "x9"), ("w4", "w5", "wzr")]:
            L.append(f"{op} {d}, {n}, {m}")
            for s in SH:
                L.append(f"{op} {d}, {n}, {m}, {s} #7")
    for op in ["bic", "bics", "orn", "eon"]:
        L.append(f"{op} x0, x1, #0xff")
    L += ["tst x0, x1", "tst w0, w1", "tst x0, #0xff", "tst w0, #0x7", "tst x0, x1, lsl #4", "mvn x0, x1", "mvn w0, w1", "mvn x0, x1, lsl #3",
          "mov x0, x1", "mov w0, w1", "mov x0, sp", "mov sp, x1", "mov wsp, w1", "mov x0, xzr", "mov w0, wzr"]
    return L

def fam_mov():
    L = []
    vals = ["0", "1", "0xffff", "0x10000", "0xffff0000", "0x123456789abcdef0", "-1", "-2", "-65536", "0xffffffffffff0000", "0x0000ffff00000000",
            "0xff00ff00ff00ff00", "0x1234", "0xabcd0000", "-0x8000", "0x7fffffff", "0x80000000", "0xffffffff", "0x100000000", "0xfffffffffffffffe",
            "4294901760", "0x5555555555555555", "0xffffffff00000000", "0xffff00000000ffff"]
    for v in vals:
        L.append(f"mov x0, #{v}")
        L.append(f"mov w0, #{v}")
    for op in ["movz", "movn", "movk"]:
        for sh in ["", ", lsl #0", ", lsl #16", ", lsl #32", ", lsl #48"]:
            L.append(f"{op} x1, #0x1234{sh}")
            L.append(f"{op} w1, #0xffff{sh}")
    return L

def fam_bitfield():
    L = []
    for op in ["lsl", "lsr", "asr", "ror"]:
        for sh in [0, 1, 7, 31, 32, 63]:
            L.append(f"{op} x0, x1, #{sh}")
        for sh in [0, 1, 31]:
            L.append(f"{op} w0, w1, #{sh}")
        L += [f"{op} x0, x1, x2", f"{op} w0, w1, w2"]
    for op in ["ubfx", "sbfx", "bfxil", "ubfiz", "sbfiz", "bfi"]:
        L += [f"{op} x0, x1, #3, #5", f"{op} w0, w1, #3, #5", f"{op} x0, x1, #0, #64" if op in ("ubfx", "sbfx", "bfxil") else f"{op} x0, x1, #1, #63",
              f"{op} w0, w1, #31, #1"]
    L += ["bfc x0, #3, #5", "bfc w0, #0, #1", "ubfm x0, x1, #3, #9", "sbfm w0, w1, #3, #9", "bfm x0, x1, #3, #9",
          "sxtb x0, w1", "sxtb w0, w1", "sxth x0, w1", "sxth w0, w1", "sxtw x0, w1", "uxtb w0, w1", "uxth w0, w1",
          "extr x0, x1, x2, #5", "extr w0, w1, w2, #5", "extr x0, x1, x2, #63"]
    return L

def fam_arith():
    L = []
    for op in ["mul", "mneg", "udiv", "sdiv", "adc", "adcs", "sbc", "sbcs"]:
        L += [f"{op} x0, x1, x2", f"{op} w0, w1, w2", f"{op} x3, xzr, x2"]
    for op in ["madd", "msub"]:
        L += [f"{op} x0, x1, x2, x3", f"{op} w0, w1, w2, w3", f"{op} x0, x1, x2, xzr"]
    for op in ["smaddl", "umaddl", "smsubl", "umsubl"]:
        L += [f"{op} x0, w1, w2, x3"]
    for op in ["smull", "umull", "smnegl", "umnegl"]:
        L += [f"{op} x0, w1, w2"]
    L += ["smulh x0, x1, x2", "umulh x0, x1, x2", "ngc x0, x1", "ngcs w0, w1"]
    for op in ["rbit", "rev", "rev16", "rev32", "clz", "cls"]:
        L += [f"{op} x0, x1", f"{op} w0, w1"] if op != "rev32" else [f"{op} x0, x1"]
    return L

def fam_cond():
    L = []
    conds = ["eq", "ne", "cs", "hs", "cc", "lo", "mi", "pl", "vs", "vc", "hi", "ls", "ge", "lt", "gt", "le", "al"]
    for cc in conds:
        L += [f"csel x0, x1, x2, {cc}", f"csinc w0, w1, w2, {cc}", f"csinv x0, x1, x2, {cc}", f"csneg x0, x1, x2, {cc}"]
        if cc != "al":
            L += [f"cset x0, {cc}", f"csetm w0, {cc}", f"cinc x0, x1, {cc}", f"cinv w0, w1, {cc}", f"cneg x0, x1, {cc}"]
        L += [f"ccmp x0, x1, #5, {cc}", f"ccmn w0, #7, #3, {cc}", f"ccmp x2, #31, #15, {cc}", f"ccmn x0, x1, #0, {cc}"]
        L += [f"b.{cc} #8"]
    return L

def fam_branch():
    L = ["b #8", "bl #-8", "b #0", "b #134217724", "b #-134217728", "cbz x0, #8", "cbnz w1, #-8", "cbz xzr, #4", "tbz x0, #3, #8", "tbnz w1, #31, #-4",
         "tbz x0, #63, #16", "tbz w0, #0, #0", "br x0", "blr x30", "ret", "ret x1", "adr x0, #8", "adr x0, #-4", "adr x1, #1048575", "adrp x0, #4096",
         "adrp x2, #-4096", "adrp x0, #0", "adr x0, #0",
         "svc #0", "svc #0x80", "hvc #1", "smc #2", "brk #1", "brk #0xffff", "hlt #0", "nop", "yield", "wfe", "wfi", "sev", "sevl", "eret", "clrex",
         "dmb ish", "dmb sy", "dmb ld", "dsb sy", "dsb ishst", "isb", "isb sy", "dmb #5", "mrs x0, nzcv", "msr nzcv, x1", "mrs x3, tpidr_el0",
         "mrs x0, cntvct_el0", "mrs x1, fpcr", "msr fpsr, x2", "mrs x0, s3_3_c4_c2_0", "bti", "csdb", "paciasp", "autiasp"]
    return L

def mem_modes(reg, sc):
    L = []
    for b in ["x0", "x5", "sp", "x30"]:
        L.append(f"[{b}]")
        L.append(f"[{b}, #0]")
        L.append(f"[{b}, #{sc}]")
        L.append(f"[{b}, #{sc * 4095}]")
        L.append(f"[{b}, #-8]")
        L.append(f"[{b}, #255]")
        L.append(f"[{b}, #-256]")
        L.append(f"[{b}, #256]")
        L.append(f"[{b}, #-8]!")
        L.append(f"[{b}, #16]!")
        L.append(f"[{b}], #8")
        L.append(f"[{b}], #-16")
    for i in ["x1", "x2"]:
        L.append(f"[x0, {i}]")
        L.append(f"[x0, {i}, lsl #0]")
        L.append(f"[x0, {i}, lsl #{sc.bit_length() - 1}]")
        L.append(f"[x0, {i}, sxtx]")
        L.append(f"[x0, {i}, sxtx #{sc.bit_length() - 1}]")
    for i in ["w1"]:
        for e in ["uxtw", "sxtw"]:
            L.append(f"[x0, {i}, {e}]")
            L.append(f"[x0, {i}, {e} #{sc.bit_length() - 1}]")
            L.append(f"[x0, {i}, {e} #0]")
    return L

def fam_ldst():
    L = []
    for op, rs, sc in [("ldr", "x3", 8), ("ldr", "w3", 4), ("str", "x3", 8), ("str", "w3", 4), ("ldr", "xzr", 8), ("str", "wzr", 4), ("ldrb", "w3", 1),
                       ("strb", "w3", 1), ("ldrh", "w3", 2), ("strh", "w3", 2), ("ldrsb", "w3", 1), ("ldrsb", "x3", 1), ("ldrsh", "w3", 2),
                       ("ldrsh", "x3", 2), ("ldrsw", "x3", 4), ("ldr", "b3", 1), ("str", "h3", 2), ("ldr", "s3", 4), ("str", "d3", 8), ("ldr", "q3", 16),
                       ("str", "q3", 16), ("ldr", "d3", 8)]:
        for m in mem_modes(rs, sc):
            L.append(f"{op} {rs}, {m}")
    for op, rs in [("ldur", "x3"), ("stur", "w3"), ("ldurb", "w3"), ("sturh", "w3"), ("ldursb", "x3"), ("ldursh", "w3"), ("ldursw", "x3"),
                   ("ldur", "d3"), ("stur", "q3"), ("ldur", "s3")]:
        for m in ["[x0]", "[x0, #-256]", "[x0, #255]", "[x0, #1]", "[sp, #-3]"]:
            L.append(f"{op} {rs}, {m}")
    L += ["ldr x0, #8", "ldr w1, #-8", "ldr s0, #4", "ldr d1, #8", "ldr q2, #16", "ldrsw x0, #4", "prfm pldl1keep, [x0]", "prfm pstl2strm, [x1, #8]",
          "prfm #5, [x0, x1]", "prfm pldl1keep, #8", "prfm plil1keep, [x0, #-8]", "prfum pldl1keep, [x0, #-8]"]
    for op in ["ldp", "stp"]:
        for r1, r2, sc in [("x1", "x2", 8), ("w1", "w2", 4), ("s1", "s2", 4), ("d1", "d2", 8), ("q1", "q2", 16), ("xzr", "x2", 8)]:
            for m in ["[x0]", f"[x0, #{sc}]", f"[x0, #-{sc}]", f"[x0, #{sc * 63}]", f"[x0, #-{sc * 64}]", f"[x0, #{sc * 64}]", f"[sp, #16]!", f"[sp], #-16", f"[x0, #{sc}]!",
                      f"[x0], #{sc}", "[x0, #1]"]:
                L.append(f"{op} {r1}, {r2}, {m}")
    L += ["ldpsw x1, x2, [x0]", "ldpsw x1, x2, [x0, #8]!", "ldpsw x1, x2, [x0], #-8", "ldnp x1, x2, [x0, #16]", "stnp w1, w2, [sp]", "ldnp q1, q2, [x0]"]
    return L

def fam_excl():
    L = []
    for op in ["ldxr", "ldaxr", "ldar", "stlr", "ldapr"]:
        for r in ["x1", "w1"]:
            L += [f"{op} {r}, [x0]", f"{op} {r}, [sp]"]
        if op != "ldapr":
            L += [f"{op}b w1, [x0]", f"{op}h w1, [x0]"]
        else:
            L += [f"{op}b w1, [x0]", f"{op}h w1, [x0]"]
    for op in ["stxr", "stlxr"]:
        L += [f"{op} w2, x1, [x0]", f"{op} w2, w1, [x0]", f"{op}b w2, w1, [x0]", f"{op}h w2, w1, [x0]"]
    L += ["ldxp x1, x2, [x0]", "ldaxp w1, w2, [x0]", "stxp w3, x1, x2, [x0]", "stlxp w3, w1, w2, [sp]"]
    for op in ["ldadd", "ldclr", "ldeor", "ldset", "ldsmax", "ldsmin", "ldumax", "ldumin", "swp"]:
        for sfx in ["", "a", "l", "al"]:
            L += [f"{op}{sfx} x1, x2, [x0]", f"{op}{sfx} w1, w2, [x0]", f"{op}{sfx}b w1, w2, [x0]", f"{op}{sfx}h w1, w2, [sp]"]
    for sfx in ["", "a", "l", "al"]:
        L += [f"cas{sfx} x1, x2, [x0]", f"cas{sfx} w1, w2, [x0]", f"cas{sfx}b w1, w2, [x0]", f"cas{sfx}h w1, w2, [x0]"]
    for op in ["stadd", "stclr", "steor", "stset", "stsmax", "stumin"]:
        for sfx in ["", "l"]:
            L += [f"{op}{sfx} x1, [x0]", f"{op}{sfx} w1, [x0]", f"{op}{sfx}b w1, [x0]", f"{op}{sfx}h w1, [x0]"]
    return L

def fam_fp():
    L = []
    for t in ["s", "d", "h"]:
        for op in ["fadd", "fsub", "fmul", "fdiv", "fmax", "fmin", "fmaxnm", "fminnm", "fnmul"]:
            L.append(f"{op} {t}0, {t}1, {t}2")
        for op in ["fabs", "fneg", "fsqrt", "frintn", "frintp", "frintm", "frintz", "frinta", "frintx", "frinti", "fmov"]:
            L.append(f"{op} {t}0, {t}1")
        for op in ["fmadd", "fmsub", "fnmadd", "fnmsub"]:
            L.append(f"{op} {t}0, {t}1, {t}2, {t}3")
        L += [f"fcmp {t}0, {t}1", f"fcmpe {t}0, {t}1", f"fcmp {t}0, #0.0", f"fcmpe {t}2, #0.0", f"fccmp {t}0, {t}1, #3, eq", f"fccmpe {t}0, {t}1, #0, ne",
              f"fcsel {t}0, {t}1, {t}2, lt"]
        for imm in ["1.0", "2.0", "0.5", "-1.0", "31.0", "0.125", "-0.25", "10.0", "1.5", "1.9375", "20.0", "0.0"]:
            L.append(f"fmov {t}0, #{imm}")
    for a, b in [("s", "d"), ("d", "s"), ("h", "s"), ("s", "h"), ("h", "d"), ("d", "h")]:
        L.append(f"fcvt {a}0, {b}1")
    for op in ["scvtf", "ucvtf"]:
        for t in ["s", "d", "h"]:
            for r in ["x1", "w1"]:
                L.append(f"{op} {t}0, {r}")
                L.append(f"{op} {t}0, {r}, #3")
    for op in ["fcvtns", "fcvtnu", "fcvtas", "fcvtau", "fcvtps", "fcvtpu", "fcvtms", "fcvtmu", "fcvtzs", "fcvtzu"]:
        for t in ["s", "d", "h"]:
            for r in ["x1", "w1"]:
                L.append(f"{op} {r}, {t}0")
    L += ["fcvtzs x1, d0, #5", "fcvtzu w1, s0, #8", "fmov w0, s1", "fmov s1, w0", "fmov x0, d1", "fmov d1, x0", "fmov x0, v1.d[1]", "fmov v1.d[1], x0",
          "fmov h0, w1", "fmov w1, h0", "fmov h0, x1", "fmov x1, h0"]
    return L

FAMS = {"addsub": fam_addsub, "logic": fam_logic, "mov": fam_mov, "bitfield": fam_bitfield, "arith": fam_arith, "cond": fam_cond, "branch": fam_branch,
        "ldst": fam_ldst, "excl": fam_excl, "fp": fam_fp}
try:
    from check_a64_neon import NEON_FAMS
    FAMS.update(NEON_FAMS)
except ImportError:
    pass

def llvm(lines):
    """-> list of hex strings or None (invalid), in line order."""
    src = "\n".join(lines) + "\n"
    r = subprocess.run([MC, "-triple=aarch64", "-mattr=" + ATTR, "-show-encoding"], input=src, capture_output=True, text=True)
    bad = set()
    for m in re.finditer(r"<stdin>:(\d+):\d+: error", r.stderr):
        bad.add(int(m.group(1)))
    encs = []
    for ln in r.stdout.split("\n"):
        m = re.search(r"encoding: \[([^\]]*)\]", ln)
        if m:
            bs = [int(x, 16) for x in m.group(1).split(",") if x.strip().startswith("0x")]
            encs.append("".join("%02x" % b for b in bs))
    out = []
    k = 0
    for i in range(len(lines)):
        if (i + 1) in bad:
            out.append(None)
        else:
            out.append(encs[k] if k < len(encs) else None)
            k += 1
    return out

def sprint(lines, workdir):
    p = os.path.join(workdir, "s.s")
    open(p, "w").write("\n".join(lines) + "\n")
    r = subprocess.run([os.path.join(ROOT, "build/sprint"), "run", "--allow-read=" + workdir, os.path.join(ROOT, "tools/asm/lines_a64.sp"), p],
                       capture_output=True, text=True)
    if r.returncode != 0:
        print("sprint failed:", r.stderr[:600])
    return r.stdout.split("\n")

def main():
    verbose = "-v" in sys.argv
    names = [a for a in sys.argv[1:] if not a.startswith("-")] or list(FAMS)
    total = bad = 0
    with tempfile.TemporaryDirectory() as wd:
        for nm in names:
            lines = FAMS[nm]()
            exp = llvm(lines)
            got = sprint(lines, wd)
            fb = 0
            for i, ln in enumerate(lines):
                e, g = exp[i], (got[i] if i < len(got) else "<missing>")
                total += 1
                if e is None:
                    # LLVM rejects it: we must reject too
                    if not g.startswith("ERR"):
                        fb += 1
                        if fb <= 12 or verbose:
                            print(f"[{nm}] should be rejected: {ln!r} -> {g}")
                elif g != e:
                    fb += 1
                    if fb <= 12 or verbose:
                        print(f"[{nm}] {ln!r}: llvm {e}  sprint {g}")
            bad += fb
            print(f"{nm}: {len(lines)} lines, {fb} differences")
    print(f"total {total}, differences {bad}")
    sys.exit(1 if bad else 0)

if __name__ == "__main__":
    main()
