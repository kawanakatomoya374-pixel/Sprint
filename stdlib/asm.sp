# asm: an x86 / x86-64 assembler written in Sprint (Intel syntax, a NASM-compatible subset), producing flat binary.
#
#   import asm
#   let r = asm.assemble(source, {bits: 16, org: 0x7c00})
#   r.bytes      # array of ints 0..255
#   r.symbols    # table: label -> address
#   fs.write_bytes("boot.img", r.bytes)
#
# Directives: bits / use16 / use32 / use64, org, db dw dd dq, resb resw resd resq, times, equ, align / alignb, section (ignored),
# global / extern (ignored), default rel|abs, %define / %assign.  Labels may be local (".loop", scoped by the last global label).
# Instructions cover real mode, protected mode and long mode system code: ALU, mov (incl. control / debug / segment registers),
# stack, jumps and calls (short / near / far, sized automatically over several passes), string ops with rep prefixes, shifts,
# in / out, lgdt / lidt / ltr, movzx / movsx, setcc / cmovcc, bt*, xchg / xadd / cmpxchg, cpuid / rdmsr / wrmsr / syscall ...
# Nothing here needs a capability: the result is data. fs.write_bytes writes it to a file, ffi.asm runs it (x86-64 hosts).
import str
import ffi
import asm_a64

let MNEM = {}

# ---- registers -----------------------------------------------------------------------------------
let REG = {}
func def_regs(names, cls, bits):
    for i in range(len(names)):
        REG[names[i]] = {name: names[i], cls: cls, num: i, bits: bits, rex: false, high: false}
def_regs(["al", "cl", "dl", "bl", "spl", "bpl", "sil", "dil", "r8b", "r9b", "r10b", "r11b", "r12b", "r13b", "r14b", "r15b"], "gpr", 8)
def_regs(["ax", "cx", "dx", "bx", "sp", "bp", "si", "di", "r8w", "r9w", "r10w", "r11w", "r12w", "r13w", "r14w", "r15w"], "gpr", 16)
def_regs(["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi", "r8d", "r9d", "r10d", "r11d", "r12d", "r13d", "r14d", "r15d"], "gpr", 32)
def_regs(["rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15"], "gpr", 64)
def_regs(["es", "cs", "ss", "ds", "fs", "gs"], "seg", 16)
def_regs(["xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11", "xmm12", "xmm13", "xmm14", "xmm15"], "xmm", 128)
def_regs(["ymm0", "ymm1", "ymm2", "ymm3", "ymm4", "ymm5", "ymm6", "ymm7", "ymm8", "ymm9", "ymm10", "ymm11", "ymm12", "ymm13", "ymm14", "ymm15"], "ymm", 256)
for i in range(16, 32):
    REG["xmm" .. to_string(i)] = {name: "xmm" .. to_string(i), cls: "xmm", num: i, bits: 128, rex: false, high: false}
    REG["ymm" .. to_string(i)] = {name: "ymm" .. to_string(i), cls: "ymm", num: i, bits: 256, rex: false, high: false}
for i in range(32):
    REG["zmm" .. to_string(i)] = {name: "zmm" .. to_string(i), cls: "zmm", num: i, bits: 512, rex: false, high: false}
for i in range(8):
    REG["k" .. to_string(i)] = {name: "k" .. to_string(i), cls: "k", num: i, bits: 64, rex: false, high: false}
def_regs(["st0", "st1", "st2", "st3", "st4", "st5", "st6", "st7"], "st", 80)
REG["st"] = REG["st0"]
def_regs(["cr0", "cr1", "cr2", "cr3", "cr4", "cr5", "cr6", "cr7", "cr8", "cr9", "cr10", "cr11", "cr12", "cr13", "cr14", "cr15"], "cr", 64)
def_regs(["dr0", "dr1", "dr2", "dr3", "dr4", "dr5", "dr6", "dr7"], "dr", 64)
for nm in ["spl", "bpl", "sil", "dil"]:
    REG[nm].rex = true
for i in range(8, 16):
    REG["r" .. to_string(i) .. "b"].rex = false
let HIGH8 = ["ah", "ch", "dh", "bh"]
for k in range(4):
    REG[HIGH8[k]] = {name: HIGH8[k], cls: "gpr", num: 4 + k, bits: 8, rex: false, high: true}
REG["r8l"] = REG["r8b"]
REG["r9l"] = REG["r9b"]
REG["r10l"] = REG["r10b"]
REG["r11l"] = REG["r11b"]
REG["r12l"] = REG["r12b"]
REG["r13l"] = REG["r13b"]
REG["r14l"] = REG["r14b"]
REG["r15l"] = REG["r15b"]
const SEGNUM = {es: 0, cs: 1, ss: 2, ds: 3, fs: 4, gs: 5}
const SEGPFX = {es: 0x26, cs: 0x2e, ss: 0x36, ds: 0x3e, fs: 0x64, gs: 0x65}
const SIZEKW = {byte: 8, word: 16, dword: 32, qword: 64, tword: 80, oword: 128, xmmword: 128, yword: 256, ymmword: 256, zword: 512, zmmword: 512}

const ALU = {add: 0, or: 1, adc: 2, sbb: 3, and: 4, sub: 5, xor: 6, cmp: 7}
const SHIFT = {rol: 0, ror: 1, rcl: 2, rcr: 3, shl: 4, sal: 4, shr: 5, sar: 7}
const CC = {o: 0, no: 1, b: 2, c: 2, nae: 2, nb: 3, nc: 3, ae: 3, e: 4, z: 4, ne: 5, nz: 5, be: 6, na: 6, nbe: 7, a: 7,
            s: 8, ns: 9, p: 10, pe: 10, np: 11, po: 11, l: 12, nge: 12, nl: 13, ge: 13, le: 14, ng: 14, nle: 15, g: 15}
const SIMPLE = {nop: [0x90], hlt: [0xf4], cli: [0xfa], sti: [0xfb], cld: [0xfc], std: [0xfd], clc: [0xf8], stc: [0xf9], cmc: [0xf5],
                wait: [0x9b], fwait: [0x9b], lahf: [0x9f], sahf: [0x9e], leave: [0xc9], int3: [0xcc], into: [0xce], int1: [0xf1], icebp: [0xf1],
                cpuid: [0x0f, 0xa2], rdtsc: [0x0f, 0x31], rdmsr: [0x0f, 0x32], wrmsr: [0x0f, 0x30], rdpmc: [0x0f, 0x33], syscall: [0x0f, 0x05],
                sysret: [0x0f, 0x07], sysenter: [0x0f, 0x34], sysexit: [0x0f, 0x35], ud2: [0x0f, 0x0b], wbinvd: [0x0f, 0x09],
                invd: [0x0f, 0x08], rsm: [0x0f, 0xaa], clts: [0x0f, 0x06], pause: [0xf3, 0x90], xlat: [0xd7], xlatb: [0xd7],
                lfence: [0x0f, 0xae, 0xe8], mfence: [0x0f, 0xae, 0xf0], sfence: [0x0f, 0xae, 0xf8], swapgs: [0x0f, 0x01, 0xf8],
                rdtscp: [0x0f, 0x01, 0xf9], monitor: [0x0f, 0x01, 0xc8], mwait: [0x0f, 0x01, 0xc9], xgetbv: [0x0f, 0x01, 0xd0],
                emms: [0x0f, 0x77], ret: [0xc3], retn: [0xc3], retf: [0xcb], retfq: [0x48, 0xcb], iret: [0xcf], iretq: [0x48, 0xcf],
                sysretq: [0x48, 0x0f, 0x07]}
# size-dependent no-operand instructions: name -> [opcode, size-bits (0: none)]
const SIZED = {pushf: [0x9c, 0], pushfw: [0x9c, 16], pushfd: [0x9c, 32], pushfq: [0x9c, 0], popf: [0x9d, 0], popfw: [0x9d, 16], popfd: [0x9d, 32], popfq: [0x9d, 0],
               pusha: [0x60, 0], pushaw: [0x60, 16], pushad: [0x60, 32], popa: [0x61, 0], popaw: [0x61, 16], popad: [0x61, 32],
               iretw: [0xcf, 16], iretd: [0xcf, 32],
               cbw: [0x98, 16], cwde: [0x98, 32], cdqe: [0x98, 64], cwd: [0x99, 16], cdq: [0x99, 32], cqo: [0x99, 64],
               movsw: [0xa5, 16], movsd: [0xa5, 32], movsq: [0xa5, 64], cmpsw: [0xa7, 16], cmpsd: [0xa7, 32], cmpsq: [0xa7, 64],
               stosw: [0xab, 16], stosd: [0xab, 32], stosq: [0xab, 64], lodsw: [0xad, 16], lodsd: [0xad, 32], lodsq: [0xad, 64],
               scasw: [0xaf, 16], scasd: [0xaf, 32], scasq: [0xaf, 64], insw: [0x6d, 16], insd: [0x6d, 32], outsw: [0x6f, 16], outsd: [0x6f, 32],
               movsb: [0xa4, 8], cmpsb: [0xa6, 8], stosb: [0xaa, 8], lodsb: [0xac, 8], scasb: [0xae, 8], insb: [0x6c, 8], outsb: [0x6e, 8]}
const DIRECTIVES = ["bits", "use16", "use32", "use64", "org", "db", "dw", "dd", "dq", "resb", "resw", "resd", "resq", "times", "equ",
                    "align", "alignb", "section", "segment", "global", "extern", "default", "cpu", "absolute", "incbin"]
const PREFIXES = {rep: 0xf3, repe: 0xf3, repz: 0xf3, repne: 0xf2, repnz: 0xf2, lock: 0xf0}

func fail(msg, line = 0):
    if line > 0:
        throw error("AsmError", "line " .. to_string(line) .. ": " .. msg)
    throw error("AsmError", msg)

# ---- tokens --------------------------------------------------------------------------------------
func is_digit(ch):
    return ch >= 48 and ch <= 57

func is_idstart(ch):
    return (ch >= 97 and ch <= 122) or (ch >= 65 and ch <= 90) or ch == 95 or ch == 46 or ch == 64 or ch == 63

func is_idchar(ch):
    return is_idstart(ch) or is_digit(ch) or ch == 36 or ch == 35 or ch == 126

func digit_val(ch):
    if ch >= 48 and ch <= 57:
        return ch - 48
    if ch >= 97 and ch <= 102:
        return ch - 87
    if ch >= 65 and ch <= 70:
        return ch - 55
    return 99

# a number literal: 123, 0x1F, 1Fh, $1F, 0b101, 101b, 0o17, 17o, 17q, 1_000
func parse_num(text):
    let s = text.lower().replace("_", "")
    let base = 10
    if s.starts_with("0x"):
        base = 16
        s = s.slice(2)
    elif s.starts_with("0b") and len(s) > 2 and not s.contains("h"):
        base = 2
        s = s.slice(2)
    elif s.starts_with("0o") or s.starts_with("0q"):
        base = 8
        s = s.slice(2)
    elif s.starts_with("0d"):
        s = s.slice(2)
    elif s.ends_with("h"):
        base = 16
        s = s.slice(0, len(s) - 1)
    elif s.ends_with("b") and len(s) > 1:
        base = 2
        s = s.slice(0, len(s) - 1)
    elif s.ends_with("o") or s.ends_with("q"):
        base = 8
        s = s.slice(0, len(s) - 1)
    elif s.ends_with("d"):
        s = s.slice(0, len(s) - 1)
    if len(s) == 0:
        return nil
    let v = 0
    for i in range(len(s)):
        let d = digit_val(s[i])
        if d >= base:
            return nil
        if base == 16:
            v = (v << 4) | d          # literals above 2^63 wrap to the 64-bit two's complement value
        elif base == 2:
            v = (v << 1) | d
        elif base == 8:
            v = (v << 3) | d
        else:
            v = v * base + d
    return v

# [kind, value] tokens: "n" number, "i" identifier, "s" string, "o" operator
func tokenize(line, ln):
    let toks = []
    let i = 0
    let n = len(line)
    while i < n:
        let ch = line[i]
        if ch == 32 or ch == 9 or ch == 13:
            i += 1
        elif ch == 59:
            break
        elif is_digit(ch):
            let j = i
            while j < n and (is_idchar(line[j]) or line[j] == 46):
                j += 1
            let v = parse_num(line.slice(i, j))
            if v == nil:
                fail("bad number '" .. line.slice(i, j) .. "'", ln)
            toks.append(["n", v])
            i = j
        elif ch == 36 and i + 1 < n and line[i + 1] == 36:
            toks.append(["i", "$$"])
            i += 2
        elif ch == 36 and (i + 1 >= n or not is_idchar(line[i + 1])):
            toks.append(["i", "$"])
            i += 1
        elif ch == 36 and i + 1 < n and digit_val(line[i + 1]) < 16:
            let j = i + 1
            while j < n and is_idchar(line[j]):
                j += 1
            let v = parse_num("0x" .. line.slice(i + 1, j))
            toks.append(["n", v])
            i = j
        elif is_idstart(ch) or ch == 36:
            let j = i + 1
            while j < n and is_idchar(line[j]):
                j += 1
            toks.append(["i", line.slice(i, j).lower() if REG_OR_KW(line.slice(i, j)) else line.slice(i, j)])
            i = j
        elif ch == 123:
            let j = i + 1
            while j < n and line[j] != 125:
                j += 1
            if j >= n:
                fail("'}' expected", ln)
            toks.append(["d", line.slice(i + 1, j).replace(" ", "").lower()])
            i = j + 1
        elif ch == 39 or ch == 34 or ch == 96:
            let j = i + 1
            while j < n and line[j] != ch:
                j += 1
            if j >= n:
                fail("unterminated string", ln)
            toks.append(["s", line.slice(i + 1, j)])
            i = j + 1
        elif (ch == 60 or ch == 62) and i + 1 < n and line[i + 1] == ch:
            toks.append(["o", line.slice(i, i + 2)])
            i += 2
        elif ch == 47 and i + 1 < n and line[i + 1] == 47:
            toks.append(["o", "//"])
            i += 2
        elif "+-*/%&|^~()[],:".contains(line.slice(i, i + 1)):
            toks.append(["o", line.slice(i, i + 1)])
            i += 1
        else:
            fail("unexpected character '" .. line.slice(i, i + 1) .. "'", ln)
    return toks

# mnemonics, registers and keywords are case-insensitive; labels keep their case
func REG_OR_KW(w):
    let l = w.lower()
    if has(REG, l) or has(SIZEKW, l) or has(SIMPLE, l) or has(SIZED, l) or has(ALU, l) or has(SHIFT, l) or has(PREFIXES, l):
        return true
    if DIRECTIVES.contains(l) or has(MNEM, l) or has_jcc(l):
        return true
    return ["rip", "short", "near", "far", "ptr", "rel", "abs", "strict", "nosplit"].contains(l)

func has_jcc(l):
    if l.starts_with("j") and has(CC, l.slice(1)):
        return true
    if l.starts_with("set") and has(CC, l.slice(3)):
        return true
    if l.starts_with("cmov") and has(CC, l.slice(4)):
        return true
    return false

# ---- expressions -----------------------------------------------------------------------------------
# a value is {v: int, n: label count (0: a plain constant), u: depends on an undefined symbol}
func mkv(v, n = 0):
    return {v: v, n: n, u: false}

func ex_peek(x):
    return x.t[x.p] if x.p < len(x.t) else nil

func ex_op(x, o):
    let t = ex_peek(x)
    return t != nil and t[0] == "o" and t[1] == o

func ex_eof(x):
    return x.p >= len(x.t)

func sym_name(c, name):
    if name.starts_with(".") and not name.starts_with(".."):
        return c.last .. name
    return name

func ex_prim(x):
    let c = x.c
    let t = ex_peek(x)
    if t == nil:
        fail("expression expected", c.line)
    x.p += 1
    if t[0] == "n":
        return mkv(t[1])
    if t[0] == "s":
        let v = 0
        let s = t[1]
        for i in range(len(s)):
            if i < 8:
                v = v | (s[i] << (8 * i))
        return mkv(v)
    if t[0] == "o":
        if t[1] == "(":
            let r = ex_or(x)
            if not ex_op(x, ")"):
                fail("')' expected", c.line)
            x.p += 1
            return r
        fail("unexpected '" .. t[1] .. "' in expression", c.line)
    let name = t[1]
    if name == "$":
        return mkv(c.here, 1)
    if name == "$$":
        return mkv(c.org0, 1)
    if has(REG, name):
        fail("register '" .. name .. "' in an expression", c.line)
    let sn = sym_name(c, name)
    let pv = c.pert[sn] if has(c.pert, sn) else 0
    if has(c.syms, sn) or has(c.prev, sn):
        let cn = c.cn[sn] if has(c.cn, sn) else 1
        if c.track != nil and cn != 0:
            c.track.append(sn)
        return mkv((c.syms[sn] if has(c.syms, sn) else c.prev[sn]) + pv, cn)
    c.undef.append(sn)
    return {v: 0, n: 1, u: true}

func ex_unary(x):
    if ex_op(x, "-"):
        x.p += 1
        let r = ex_unary(x)
        return {v: -r.v, n: -r.n, u: r.u}
    if ex_op(x, "+"):
        x.p += 1
        return ex_unary(x)
    if ex_op(x, "~"):
        x.p += 1
        let r = ex_unary(x)
        return {v: ~r.v, n: r.n, u: r.u}
    return ex_prim(x)

func ex_mul(x):
    let a = ex_unary(x)
    while true:
        let t = ex_peek(x)
        if t == nil or t[0] != "o" or not ["*", "/", "//", "%"].contains(t[1]):
            break
        x.p += 1
        let b = ex_unary(x)
        let u = a.u or b.u
        let v = 0
        if not u:
            if t[1] == "*":
                v = a.v * b.v
            else:
                if b.v == 0:
                    fail("division by zero", x.c.line)
                if t[1] == "%":
                    v = a.v % b.v
                else:
                    v = a.v // b.v
        a = {v: v, n: a.n + b.n, u: u}
    return a

func ex_add(x):
    let a = ex_mul(x)
    while true:
        if ex_op(x, "+"):
            x.p += 1
            let b = ex_mul(x)
            a = {v: a.v + b.v, n: a.n + b.n, u: a.u or b.u}
        elif ex_op(x, "-"):
            x.p += 1
            let b = ex_mul(x)
            a = {v: a.v - b.v, n: a.n - b.n, u: a.u or b.u}
        else:
            break
    return a

func ex_shift(x):
    let a = ex_add(x)
    while true:
        let t = ex_peek(x)
        if t == nil or t[0] != "o" or not ["<<", ">>"].contains(t[1]):
            break
        x.p += 1
        let b = ex_add(x)
        let v = 0
        if not (a.u or b.u):
            v = (a.v << b.v) if t[1] == "<<" else (a.v >> b.v)
        a = {v: v, n: a.n + b.n, u: a.u or b.u}
    return a

func ex_and(x):
    let a = ex_shift(x)
    while ex_op(x, "&"):
        x.p += 1
        let b = ex_shift(x)
        a = {v: a.v & b.v, n: a.n + b.n, u: a.u or b.u}
    return a

func ex_xor(x):
    let a = ex_and(x)
    while ex_op(x, "^"):
        x.p += 1
        let b = ex_and(x)
        a = {v: a.v ^ b.v, n: a.n + b.n, u: a.u or b.u}
    return a

func ex_or(x):
    let a = ex_xor(x)
    while ex_op(x, "|"):
        x.p += 1
        let b = ex_xor(x)
        a = {v: a.v | b.v, n: a.n + b.n, u: a.u or b.u}
    return a

func eval_toks(c, toks):
    let x = {c: c, t: toks, p: 0}
    let r = ex_or(x)
    if not ex_eof(x):
        fail("unexpected '" .. to_string(x.t[x.p][1]) .. "' after the expression", c.line)
    return r

# ---- operands ----------------------------------------------------------------------------------------
func split_commas(toks):
    let out = []
    let cur = []
    let depth = 0
    for t in toks:
        if t[0] == "o" and (t[1] == "(" or t[1] == "["):
            depth += 1
        elif t[0] == "o" and (t[1] == ")" or t[1] == "]"):
            depth -= 1
        if depth == 0 and t[0] == "o" and t[1] == ",":
            out.append(cur)
            cur = []
        else:
            cur.append(t)
    if len(cur) > 0 or len(out) > 0:
        out.append(cur)
    return out

func is_reg_tok(t):
    return t[0] == "i" and has(REG, t[1])

# split a token list at depth-0 '+' / '-' into signed terms
func split_terms(toks):
    let terms = []
    let cur = []
    let sign = 1
    let depth = 0
    for t in toks:
        if t[0] == "o" and t[1] == "(":
            depth += 1
        elif t[0] == "o" and t[1] == ")":
            depth -= 1
        if depth == 0 and t[0] == "o" and (t[1] == "+" or t[1] == "-") and len(cur) > 0:
            terms.append([sign, cur])
            cur = []
            sign = 1 if t[1] == "+" else -1
        elif depth == 0 and t[0] == "o" and t[1] == "-" and len(cur) == 0:
            sign = -sign
        elif depth == 0 and t[0] == "o" and t[1] == "+" and len(cur) == 0:
            sign = sign
        else:
            cur.append(t)
    if len(cur) > 0:
        terms.append([sign, cur])
    return terms

func parse_mem(c, o, toks):
    o.k = "mem"
    let i = 0
    let relkw = false
    let abskw = false
    while i < len(toks):
        let t = toks[i]
        if t[0] == "i" and t[1] == "rel":
            relkw = true
            i += 1
        elif t[0] == "i" and t[1] == "abs":
            abskw = true
            i += 1
        elif t[0] == "i" and has(SEGNUM, t[1]) and i + 1 < len(toks) and toks[i + 1][0] == "o" and toks[i + 1][1] == ":":
            o.seg = t[1]
            i += 2
        else:
            break
    let regs = []
    let vsib = nil
    let disp = 0
    let dn = 0
    let du = false
    let rip = false
    for term in split_terms(toks.slice(i)):
        let sign = term[0]
        let tt = term[1]
        let ridx = -1
        for j in range(len(tt)):
            if tt[j][0] == "i" and (has(REG, tt[j][1]) or tt[j][1] == "rip"):
                ridx = j
                break
        if ridx < 0:
            let v = eval_toks(c, tt)
            disp += sign * v.v
            dn += v.n
            du = du or v.u
        else:
            let nm = tt[ridx][1]
            let coef = 1
            if len(tt) > 1:
                if ridx == 0 and tt[1][0] == "o" and tt[1][1] == "*":
                    coef = eval_toks(c, tt.slice(2)).v
                elif ridx == len(tt) - 1 and tt[ridx - 1][0] == "o" and tt[ridx - 1][1] == "*":
                    coef = eval_toks(c, tt.slice(0, ridx - 1)).v
                else:
                    fail("invalid memory operand", c.line)
            if sign < 0:
                fail("a register cannot be subtracted in an address", c.line)
            if nm == "rip":
                rip = true
            elif has(REG, nm) and (REG[nm].cls == "xmm" or REG[nm].cls == "ymm" or REG[nm].cls == "zmm"):
                if c.bits != 64 and REG[nm].num >= 8:
                    fail("'" .. nm .. "' needs 64-bit mode", c.line)
                vsib = [REG[nm], coef]
            else:
                let r = REG[nm]
                if r.cls != "gpr" or r.bits == 8:
                    fail("invalid register '" .. nm .. "' in an address", c.line)
                if c.bits != 64 and (r.bits == 64 or r.num >= 8):
                    fail("'" .. nm .. "' needs 64-bit mode", c.line)
                if c.bits == 64 and r.bits == 16:
                    fail("16-bit addressing is not available in 64-bit mode", c.line)
                regs.append([r, coef])
    o.disp = disp
    o.dn = dn
    o.du = du
    o.base = nil
    o.index = nil
    o.scale = 1
    o.abits = nil
    o.rip = false
    o.ripabs = false
    o.vsib = false
    if vsib != nil:
        # a vector index register (gather / scatter): [base + vector*scale + disp]
        if len(regs) > 1 or (len(regs) == 1 and regs[0][1] != 1):
            fail("invalid vector address", c.line)
        if not [1, 2, 4, 8].contains(vsib[1]):
            fail("invalid scale " .. to_string(vsib[1]), c.line)
        o.vsib = true
        o.index = vsib[0]
        o.scale = vsib[1]
        o.abits = regs[0][0].bits if len(regs) == 1 else c.bits
        if len(regs) == 1:
            o.base = regs[0][0]
        return o
    if rip:
        if len(regs) > 0:
            fail("rip cannot be combined with other registers", c.line)
        if c.bits != 64:
            fail("rip-relative addressing needs 64-bit mode", c.line)
        o.rip = true
        o.abits = 64
        return o
    if len(regs) == 0:
        if c.bits == 64 and ((relkw or (c.default_rel and not abskw))):
            o.rip = true
            o.ripabs = true
            o.abits = 64
        return o
    let ab = regs[0][0].bits
    for r in regs:
        if r[0].bits != ab:
            fail("mixed register sizes in an address", c.line)
    o.abits = ab
    if len(regs) > 2:
        fail("too many registers in an address", c.line)
    if len(regs) == 2:
        let r0 = regs[0]
        let r1 = regs[1]
        if r0[1] != 1 and r1[1] == 1:
            let t = r0
            r0 = r1
            r1 = t
        if r0[1] != 1:
            fail("invalid scale in an address", c.line)
        o.base = r0[0]
        o.index = r1[0]
        o.scale = r1[1]
        if ab == 16:
            if o.scale != 1:
                fail("16-bit addresses cannot be scaled", c.line)
            # normalise to base = bx/bp, index = si/di
            if o.base.name == "si" or o.base.name == "di":
                let t = o.base
                o.base = o.index
                o.index = t
        elif o.scale == 1 and o.index.num == 4:
            let t = o.base
            o.base = o.index
            o.index = t
    else:
        if regs[0][1] == 1:
            o.base = regs[0][0]
        else:
            o.index = regs[0][0]
            o.scale = regs[0][1]
            if ab == 16:
                fail("16-bit addresses cannot be scaled", c.line)
    if o.base == nil and o.index != nil and o.scale == 2 and ab != 16:
        o.base = o.index       # NASM: [eax*2] is [eax+eax]
        o.scale = 1
    if not [1, 2, 4, 8].contains(o.scale):
        fail("invalid scale " .. to_string(o.scale), c.line)
    if o.index != nil and o.index.num == 4 and ab != 16:
        fail("esp / rsp cannot be an index register", c.line)
    return o

func parse_operand0(c, toks):
    let o = {k: nil, size: 0, near: false, short: false, far: false, seg: nil}
    let i = 0
    while i < len(toks) and toks[i][0] == "i":
        let w = toks[i][1]
        if has(SIZEKW, w):
            o.size = SIZEKW[w]
        elif w == "short":
            o.short = true
        elif w == "near":
            o.near = true
        elif w == "far":
            o.far = true
        elif w == "strict" or w == "ptr" or w == "nosplit":
            pass
        else:
            break
        i += 1
    let rest = toks.slice(i)
    if len(rest) == 0:
        fail("operand expected", c.line)
    if len(rest) >= 3 and rest[0][0] == "i" and has(SEGNUM, rest[0][1]) and rest[1][0] == "o" and rest[1][1] == ":" and rest[2][0] == "o" and rest[2][1] == "[":
        o.seg = rest[0][1]
        rest = rest.slice(2)
    if rest[0][0] == "o" and rest[0][1] == "[":
        let last = rest[len(rest) - 1]
        if not (last[0] == "o" and last[1] == "]"):
            fail("']' expected", c.line)
        return parse_mem(c, o, rest.slice(1, len(rest) - 1))
    if len(rest) == 4 and rest[0][0] == "i" and rest[0][1] == "st" and rest[1][1] == "(" and rest[2][0] == "n" and rest[3][1] == ")" and rest[2][1] >= 0 and rest[2][1] < 8:
        o.k = "reg"
        o.reg = REG["st" .. to_string(rest[2][1])]
        return o
    if len(rest) == 1 and is_reg_tok(rest[0]):
        o.k = "reg"
        o.reg = REG[rest[0][1]]
        if c.bits != 64 and ((o.reg.cls == "gpr" and (o.reg.bits == 64 or o.reg.rex)) or o.reg.num >= 8):
            fail("'" .. o.reg.name .. "' needs 64-bit mode", c.line)
        return o
    # far pointer seg:offset
    let depth = 0
    for j in range(len(rest)):
        let t = rest[j]
        if t[0] == "o" and (t[1] == "(" or t[1] == "["):
            depth += 1
        elif t[0] == "o" and (t[1] == ")" or t[1] == "]"):
            depth -= 1
        elif depth == 0 and t[0] == "o" and t[1] == ":":
            o.k = "far"
            o.seg_v = eval_toks(c, rest.slice(0, j))
            o.off_v = eval_toks(c, rest.slice(j + 1))
            return o
    let v = eval_toks(c, rest)
    o.k = "imm"
    o.v = v.v
    o.n = v.n
    o.u = v.u
    return o

# strips trailing {k1} {z} {1to16} {sae} {rn-sae} decorations
func parse_operand(c, toks):
    let n = len(toks)
    let decos = []
    while n > 0 and toks[n - 1][0] == "d":
        decos.append(toks[n - 1][1])
        n -= 1
    if len(decos) == 0:
        return parse_operand0(c, toks)
    if n == 0:
        return {k: "deco", deco: decos, size: 0}
    let o = parse_operand0(c, toks.slice(0, n))
    o.deco = decos
    return o

# ---- encoding helpers -------------------------------------------------------------------------------
func cat(...parts):
    let out = []
    for p in parts:
        for b in p:
            out.append(b)
    return out

func le(v, n):
    let out = []
    for i in range(n):
        out.append((v >> (8 * i)) & 255)
    return out

func fits8(v):
    return v >= -128 and v <= 127

# a constant that fits a sign-extended imm8 once wrapped to the operand size (0xFFFF in a 16-bit operation is -1)
func fits8s(v, size):
    if size < 64:
        let w = v & ((1 << size) - 1)
        if w >= (1 << (size - 1)):
            w -= 1 << size
        return fits8(w)
    return fits8(v)

# an immediate that can be shrunk: a known constant (no labels)
func is_const(o):
    return o.k == "imm" and o.n == 0 and not o.u

const SCALEBITS = {1: 0, 2: 1, 4: 2, 8: 3}
const RM16 = {"bx+si": 0, "bx+di": 1, "bp+si": 2, "bp+di": 3, "si": 4, "di": 5, "bp": 6, "bx": 7}

# ModRM (+ SIB + displacement) for operand `rm` with register field `regf`
func modrm(c, regf, rm, dn = 1):
    let r = {b: [], x: 0, bb: 0, ad: 0, rip: -1, ripabs: false, target: 0}
    let rf = (regf & 7) << 3
    if rm.k == "reg":
        r.b.append(0xc0 | rf | (rm.reg.num & 7))
        r.bb = rm.reg.num >> 3
        return r
    let ab = rm.abits if rm.abits != nil else c.bits
    r.ad = ab
    let d = rm.disp
    let known = rm.dn == 0 and not rm.du
    if ab == 16:
        if c.bits == 64:
            fail("16-bit addressing is not available in 64-bit mode", c.line)
        if rm.base == nil and rm.index == nil:
            r.b = cat([0x06 | rf], le(d, 2))
            return r
        let key = rm.base.name if rm.index == nil else rm.base.name .. "+" .. rm.index.name
        if rm.base == nil:
            key = rm.index.name
        if not has(RM16, key):
            fail("invalid 16-bit address '" .. key .. "'", c.line)
        let code = RM16[key]
        if known and d == 0 and code != 6:
            r.b = [rf | code]
        elif known and fits8(d):
            r.b = cat([0x40 | rf | code], le(d, 1))
        else:
            r.b = cat([0x80 | rf | code], le(d, 2))
        return r
    if rm.rip:
        r.b = [0x05 | rf, 0, 0, 0, 0]
        r.rip = 1
        r.ripabs = rm.ripabs
        r.target = d
        return r
    if rm.base == nil and rm.index == nil:
        if ab == 64:
            r.b = cat([0x04 | rf, 0x25], le(d, 4))
        else:
            r.b = cat([0x05 | rf], le(d, 4))
        return r
    let idx = rm.index
    let base = rm.base
    if idx != nil:
        r.x = (idx.num >> 3) & 1
    if base == nil:
        r.b = cat([0x04 | rf, (SCALEBITS[rm.scale] << 6) | ((idx.num & 7) << 3) | 5], le(d, 4))
        return r
    r.bb = base.num >> 3
    let bn = base.num & 7
    let mod = 2
    let d8 = d
    let c8 = fits8(d)
    if dn > 1:
        c8 = (d // dn) * dn == d and fits8(d // dn)
        d8 = d // dn
    if known and d == 0 and bn != 5:
        mod = 0
    elif known and c8:
        mod = 1
    let disp = [] if mod == 0 else (le(d8, 1) if mod == 1 else le(d, 4))
    if idx != nil or bn == 4:
        let ib = 4 if idx == nil else (idx.num & 7)
        let sc = 0 if idx == nil else SCALEBITS[rm.scale]
        r.b = cat([(mod << 6) | rf | 4, (sc << 6) | (ib << 3) | bn], disp)
    else:
        r.b = cat([(mod << 6) | rf | bn], disp)
    return r

# Assembles one instruction from a spec:
#   opsz: operand size in bits (8 / 16 / 32 / 64) for the 0x66 prefix and REX.W; p66: force / suppress 0x66
#   opc: opcode bytes; regf: ModRM.reg (register number 0..15 or an opcode extension); rm: operand in ModRM.rm (or nil)
#   imm: immediate bytes appended at the end; bregs: register operands to check for the byte-register / REX rules
func build(c, sp):
    let m = nil
    let regf = sp.regf if sp.regf != nil else 0
    if sp.rm != nil:
        m = modrm(c, regf, sp.rm)
    let opsz = sp.opsz if sp.opsz != nil else 0
    let p66 = false
    if sp.p66 != nil:
        p66 = sp.p66
    else:
        p66 = (opsz == 16 and c.bits != 16) or (opsz == 32 and c.bits == 16)
    let rex = 0
    let need = false
    if opsz == 64 and not sp.norexw:
        rex = rex | 8
    if ((regf >> 3) & 1) == 1:
        rex = rex | 4
    if sp.opreg != nil and sp.opreg >= 8:
        rex = rex | 1
    if m != nil:
        if m.x == 1:
            rex = rex | 2
        if m.bb == 1:
            rex = rex | 1
    let high = false
    if sp.bregs != nil:
        for r in sp.bregs:
            if r.bits == 8 and r.cls == "gpr":
                if r.rex or r.num >= 8:
                    need = true
                if r.high:
                    high = true
    if rex != 0 or need:
        if c.bits != 64:
            fail("64-bit registers / operands need 64-bit mode", c.line)
        if high:
            fail("ah / ch / dh / bh cannot be used with a REX prefix", c.line)
        rex = rex | 0x40
    let out = []
    let sg = sp.seg
    if sg == nil and sp.rm != nil and sp.rm.k == "mem":
        sg = sp.rm.seg
    if sg != nil:
        out.append(SEGPFX[sg])
    if p66:
        out.append(0x66)
    if m != nil and m.ad != 0 and m.ad != c.bits:
        out.append(0x67)
    if sp.extra != nil:
        out.append(sp.extra)
    if rex != 0:
        out.append(rex)
    for k in range(len(sp.opc)):
        out.append(sp.opc[k] + (sp.opreg & 7 if sp.opreg != nil and k == len(sp.opc) - 1 else 0))
    let mpos = len(out)
    if m != nil:
        for b in m.b:
            out.append(b)
    let imm = sp.imm if sp.imm != nil else []
    for b in imm:
        out.append(b)
    if m != nil and m.rip >= 0:
        let end = c.here + len(out)
        let rel = m.target - end if m.ripabs else m.target
        if m.ripabs:
            rel = m.target - end
        let at = mpos + 1
        for k in range(4):
            out[at + k] = (rel >> (8 * k)) & 255
    return out

# ---- instructions -------------------------------------------------------------------------------------

func is_gpr(o):
    return o.k == "reg" and o.reg.cls == "gpr"

func is_rm(o):
    return o.k == "mem" or is_gpr(o)

func need_ops(c, mn, o, lo, hi = nil):
    let hi2 = lo if hi == nil else hi
    if len(o) < lo or len(o) > hi2:
        fail("'" .. mn .. "' takes " .. to_string(lo) .. (("-" .. to_string(hi2)) if hi2 != lo else "") .. " operand(s), got " .. to_string(len(o)), c.line)

func mode_osz(c):
    return 16 if c.bits == 16 else 32

# operand size of a pair: from a register, else from an explicit size on the memory operand / immediate
func pick_size(c, a, b):
    let s = 0
    for o in [a, b]:
        if o != nil and is_gpr(o):
            if s != 0 and s != o.reg.bits:
                fail("mismatch in operand sizes", c.line)
            s = o.reg.bits
    if s == 0:
        for o in [a, b]:
            if o != nil and o.k != "reg" and o.size > 0:
                s = o.size
    elif a != nil and b != nil:
        for o in [a, b]:
            if o.k == "mem" and o.size > 0 and o.size != s:
                fail("mismatch in operand sizes", c.line)
    return s

func imm_bytes(c, o, size):
    let n = 4 if size == 64 else size // 8
    return le(o.v, n)

func bregs_of(ops):
    let rs = []
    for o in ops:
        if o != nil and o.k == "reg":
            rs.append(o.reg)
    return rs

func spec(c, opc, regf, rm, opsz, imm, ops):
    return build(c, {opc: opc, regf: regf, rm: rm, opsz: opsz, imm: imm, bregs: bregs_of(ops)})

# the ALU group: add or adc sbb and sub xor cmp
func h_alu(c, n, o):
    need_ops(c, "alu", o, 2)
    let a = o[0]
    let b = o[1]
    if b.k == "imm":
        if not is_rm(a):
            fail("invalid operands", c.line)
        let size = pick_size(c, a, nil)
        if size == 0:
            fail("operation size not specified", c.line)
        if size == 8:
            if is_gpr(a) and a.reg.num == 0:
                return spec(c, [n * 8 + 4], 0, nil, 8, le(b.v, 1), [a])
            return spec(c, [0x80], n, a, 8, le(b.v, 1), [a])
        if is_const(b) and fits8s(b.v, size):
            return spec(c, [0x83], n, a, size, le(b.v, 1), [a])
        if is_gpr(a) and a.reg.num == 0:
            return spec(c, [n * 8 + 5], 0, nil, size, imm_bytes(c, b, size), [a])
        return spec(c, [0x81], n, a, size, imm_bytes(c, b, size), [a])
    let size = pick_size(c, a, b)
    if size == 0:
        fail("operation size not specified", c.line)
    let w = 0 if size == 8 else 1
    if is_gpr(a) and is_gpr(b):
        return spec(c, [n * 8 + w], b.reg.num, a, size, [], [a, b])
    if a.k == "mem" and is_gpr(b):
        return spec(c, [n * 8 + w], b.reg.num, a, size, [], [b])
    if is_gpr(a) and b.k == "mem":
        return spec(c, [n * 8 + 2 + w], a.reg.num, b, size, [], [a])
    fail("invalid operands", c.line)

func h_mov(c, o):
    need_ops(c, "mov", o, 2)
    let a = o[0]
    let b = o[1]
    if a.k == "reg" and (a.reg.cls == "cr" or a.reg.cls == "dr") and is_gpr(b):
        return build(c, {opc: [0x0f, 0x22 if a.reg.cls == "cr" else 0x23], regf: a.reg.num, rm: b, opsz: 0})
    if b.k == "reg" and (b.reg.cls == "cr" or b.reg.cls == "dr") and is_gpr(a):
        return build(c, {opc: [0x0f, 0x20 if b.reg.cls == "cr" else 0x21], regf: b.reg.num, rm: a, opsz: 0})
    if a.k == "reg" and a.reg.cls == "seg":
        if not is_rm(b):
            fail("invalid operands", c.line)
        return build(c, {opc: [0x8e], regf: a.reg.num, rm: b, opsz: 0})
    if b.k == "reg" and b.reg.cls == "seg":
        if not is_rm(a):
            fail("invalid operands", c.line)
        let sz = a.reg.bits if a.k == "reg" else 0
        return build(c, {opc: [0x8c], regf: b.reg.num, rm: a, opsz: sz})
    if is_gpr(a):
        let size = a.reg.bits
        if is_gpr(b):
            if b.reg.bits != size:
                fail("mismatch in operand sizes", c.line)
            return spec(c, [0x88 if size == 8 else 0x89], b.reg.num, a, size, [], [a, b])
        if b.k == "mem":
            if b.size > 0 and b.size != size:
                fail("mismatch in operand sizes", c.line)
            if a.reg.num == 0 and b.base == nil and b.index == nil and not b.rip and c.bits != 64:
                return build(c, {opc: [0xa0 if size == 8 else 0xa1], opsz: size, imm: le(b.disp, c.bits // 8), seg: b.seg, bregs: [a.reg]})
            return spec(c, [0x8a if size == 8 else 0x8b], a.reg.num, b, size, [], [a])
        if b.k == "imm":
            if size == 8:
                return build(c, {opc: [0xb0], opreg: a.reg.num, opsz: 8, imm: le(b.v, 1), bregs: [a.reg]})
            if size == 64:
                if is_const(b) and b.v >= 0 and b.v < 4294967296:
                    return build(c, {opc: [0xb8], opreg: a.reg.num, opsz: 32, imm: le(b.v, 4)})
                if is_const(b) and b.v < 0 and b.v >= -2147483648:
                    return build(c, {opc: [0xc7], regf: 0, rm: a, opsz: 64, imm: le(b.v, 4)})
                return build(c, {opc: [0xb8], opreg: a.reg.num, opsz: 64, imm: le(b.v, 8)})
            return build(c, {opc: [0xb8], opreg: a.reg.num, opsz: size, imm: imm_bytes(c, b, size)})
        fail("invalid operands", c.line)
    if a.k == "mem":
        if is_gpr(b):
            let size = b.reg.bits
            if a.size > 0 and a.size != size:
                fail("mismatch in operand sizes", c.line)
            if b.reg.num == 0 and a.base == nil and a.index == nil and not a.rip and c.bits != 64:
                return build(c, {opc: [0xa2 if size == 8 else 0xa3], opsz: size, imm: le(a.disp, c.bits // 8), seg: a.seg, bregs: [b.reg]})
            return spec(c, [0x88 if size == 8 else 0x89], b.reg.num, a, size, [], [b])
        if b.k == "imm":
            let size = a.size
            if size == 0:
                fail("operation size not specified", c.line)
            if size == 8:
                return spec(c, [0xc6], 0, a, 8, le(b.v, 1), [])
            return spec(c, [0xc7], 0, a, size, imm_bytes(c, b, size), [])
    fail("invalid operands for mov", c.line)

func h_xchg(c, o):
    need_ops(c, "xchg", o, 2)
    let a = o[0]
    let b = o[1]
    if is_gpr(a) and is_gpr(b):
        let size = a.reg.bits
        if b.reg.bits != size:
            fail("mismatch in operand sizes", c.line)
        if size != 8 and (a.reg.num == 0 or b.reg.num == 0) and not (a.reg.num == 0 and b.reg.num == 0 and size == 32 and c.bits == 64):
            let r = b if a.reg.num == 0 else a
            return build(c, {opc: [0x90], opreg: r.reg.num, opsz: size})
        return spec(c, [0x86 if size == 8 else 0x87], a.reg.num, b, size, [], [a, b])
    if a.k == "mem" and is_gpr(b):
        return spec(c, [0x86 if b.reg.bits == 8 else 0x87], b.reg.num, a, b.reg.bits, [], [b])
    if is_gpr(a) and b.k == "mem":
        return spec(c, [0x86 if a.reg.bits == 8 else 0x87], a.reg.num, b, a.reg.bits, [], [a])
    fail("invalid operands for xchg", c.line)

func h_lea(c, o):
    need_ops(c, "lea", o, 2)
    if not (is_gpr(o[0]) and o[1].k == "mem"):
        fail("invalid operands for lea", c.line)
    return spec(c, [0x8d], o[0].reg.num, o[1], o[0].reg.bits, [], [o[0]])

# default stack operand size: 16 (real mode) / 32 / 64
func stack_osz(c):
    return c.bits

func h_push(c, o):
    need_ops(c, "push", o, 1)
    let a = o[0]
    let dflt = c.bits
    if is_gpr(a):
        let sz = a.reg.bits
        if sz == 8 or (sz == 64 and c.bits != 64) or (sz == 32 and c.bits == 64):
            fail("invalid operand size for push", c.line)
        return build(c, {opc: [0x50], opreg: a.reg.num, opsz: sz, norexw: true})
    if a.k == "reg" and a.reg.cls == "seg":
        let n = a.reg.name
        if c.bits == 64 and (n == "es" or n == "cs" or n == "ss" or n == "ds"):
            fail("push " .. n .. " is not valid in 64-bit mode", c.line)
        let opc = {es: [0x06], cs: [0x0e], ss: [0x16], ds: [0x1e], fs: [0x0f, 0xa0], gs: [0x0f, 0xa8]}[n]
        return build(c, {opc: opc, opsz: 0})
    if a.k == "imm":
        let sz = a.size if a.size > 0 else dflt
        if is_const(a) and fits8(a.v):
            return build(c, {opc: [0x6a], opsz: 0, p66: (sz == 16 and c.bits != 16) or (sz == 32 and c.bits == 16), imm: le(a.v, 1)})
        let isz = 16 if sz == 16 else 32
        return build(c, {opc: [0x68], opsz: 0, p66: (sz == 16 and c.bits != 16) or (sz == 32 and c.bits == 16), imm: le(a.v, isz // 8)})
    if a.k == "mem":
        let sz = a.size if a.size > 0 else dflt
        return build(c, {opc: [0xff], regf: 6, rm: a, opsz: sz, norexw: true})
    fail("invalid operand for push", c.line)

func h_pop(c, o):
    need_ops(c, "pop", o, 1)
    let a = o[0]
    if is_gpr(a):
        let sz = a.reg.bits
        if sz == 8 or (sz == 64 and c.bits != 64) or (sz == 32 and c.bits == 64):
            fail("invalid operand size for pop", c.line)
        return build(c, {opc: [0x58], opreg: a.reg.num, opsz: sz, norexw: true})
    if a.k == "reg" and a.reg.cls == "seg":
        let n = a.reg.name
        if n == "cs":
            fail("pop cs is not valid", c.line)
        if c.bits == 64 and (n == "es" or n == "ss" or n == "ds"):
            fail("pop " .. n .. " is not valid in 64-bit mode", c.line)
        let opc = {es: [0x07], ss: [0x17], ds: [0x1f], fs: [0x0f, 0xa1], gs: [0x0f, 0xa9]}[n]
        return build(c, {opc: opc, opsz: 0})
    if a.k == "mem":
        let sz = a.size if a.size > 0 else c.bits
        return build(c, {opc: [0x8f], regf: 0, rm: a, opsz: sz, norexw: true})
    fail("invalid operand for pop", c.line)

func h_incdec(c, n, o):
    need_ops(c, "inc/dec", o, 1)
    let a = o[0]
    if not is_rm(a):
        fail("invalid operand", c.line)
    let size = pick_size(c, a, nil)
    if size == 0:
        fail("operation size not specified", c.line)
    if is_gpr(a) and size != 8 and c.bits != 64:
        return build(c, {opc: [0x40 + 8 * n], opreg: a.reg.num, opsz: size})
    return spec(c, [0xfe if size == 8 else 0xff], n, a, size, [], [a])

func h_group3(c, n, o):
    need_ops(c, "group3", o, 1)
    let a = o[0]
    if not is_rm(a):
        fail("invalid operand", c.line)
    let size = pick_size(c, a, nil)
    if size == 0:
        fail("operation size not specified", c.line)
    return spec(c, [0xf6 if size == 8 else 0xf7], n, a, size, [], [a])

func h_imul(c, o):
    need_ops(c, "imul", o, 1, 3)
    if len(o) == 1:
        return h_group3(c, 5, o)
    let a = o[0]
    let b = o[1]
    if not is_gpr(a) or a.reg.bits == 8:
        fail("invalid operands for imul", c.line)
    let size = a.reg.bits
    if len(o) == 2 and b.k == "imm":
        return h_imul(c, [a, a, b])
    if len(o) == 2:
        if not is_rm(b):
            fail("invalid operands for imul", c.line)
        return spec(c, [0x0f, 0xaf], a.reg.num, b, size, [], [a, b])
    let m = o[1]
    let im = o[2]
    if not is_rm(m) or im.k != "imm":
        fail("invalid operands for imul", c.line)
    if is_const(im) and fits8s(im.v, size):
        return spec(c, [0x6b], a.reg.num, m, size, le(im.v, 1), [a, m])
    return spec(c, [0x69], a.reg.num, m, size, imm_bytes(c, im, size), [a, m])

func h_test(c, o):
    need_ops(c, "test", o, 2)
    let a = o[0]
    let b = o[1]
    if b.k == "imm":
        let size = pick_size(c, a, nil)
        if size == 0:
            fail("operation size not specified", c.line)
        if is_gpr(a) and a.reg.num == 0:
            return spec(c, [0xa8 if size == 8 else 0xa9], 0, nil, size, le(b.v, 1) if size == 8 else imm_bytes(c, b, size), [a])
        return spec(c, [0xf6 if size == 8 else 0xf7], 0, a, size, le(b.v, 1) if size == 8 else imm_bytes(c, b, size), [a])
    let size = pick_size(c, a, b)
    if size == 0:
        fail("operation size not specified", c.line)
    let w = 0 if size == 8 else 1
    if is_gpr(b) and is_rm(a):
        return spec(c, [0x84 + w], b.reg.num, a, size, [], [a, b])
    if is_gpr(a) and b.k == "mem":
        return spec(c, [0x84 + w], a.reg.num, b, size, [], [a])
    fail("invalid operands for test", c.line)

func h_shift(c, n, o):
    need_ops(c, "shift", o, 2)
    let a = o[0]
    let b = o[1]
    if not is_rm(a):
        fail("invalid operands", c.line)
    let size = pick_size(c, a, nil)
    if size == 0:
        fail("operation size not specified", c.line)
    let w = 0 if size == 8 else 1
    if b.k == "reg" and b.reg.name == "cl":
        return spec(c, [0xd2 + w], n, a, size, [], [a])
    if b.k != "imm":
        fail("shift count must be cl or an immediate", c.line)
    if is_const(b) and b.v == 1:
        return spec(c, [0xd0 + w], n, a, size, [], [a])
    return spec(c, [0xc0 + w], n, a, size, le(b.v, 1), [a])

func h_shxd(c, base, o):
    need_ops(c, "shld/shrd", o, 3)
    let a = o[0]
    let b = o[1]
    let k = o[2]
    if not (is_rm(a) and is_gpr(b)):
        fail("invalid operands", c.line)
    let size = b.reg.bits
    if k.k == "reg" and k.reg.name == "cl":
        return spec(c, [0x0f, base + 1], b.reg.num, a, size, [], [a, b])
    return spec(c, [0x0f, base], b.reg.num, a, size, le(k.v, 1), [a, b])

func h_io(c, mn, o):
    need_ops(c, mn, o, 2)
    if mn == "in":
        let a = o[0]
        let p = o[1]
        if not (is_gpr(a) and a.reg.num == 0):
            fail("in needs al / ax / eax", c.line)
        let size = a.reg.bits
        if p.k == "reg" and p.reg.name == "dx":
            return build(c, {opc: [0xec if size == 8 else 0xed], opsz: size})
        return build(c, {opc: [0xe4 if size == 8 else 0xe5], opsz: size, imm: le(p.v, 1)})
    let p = o[0]
    let a = o[1]
    if not (is_gpr(a) and a.reg.num == 0):
        fail("out needs al / ax / eax", c.line)
    let size = a.reg.bits
    if p.k == "reg" and p.reg.name == "dx":
        return build(c, {opc: [0xee if size == 8 else 0xef], opsz: size})
    return build(c, {opc: [0xe6 if size == 8 else 0xe7], opsz: size, imm: le(p.v, 1)})

func h_movx(c, signed, o):
    need_ops(c, "movzx/movsx", o, 2)
    let a = o[0]
    let b = o[1]
    if not is_gpr(a) or a.reg.bits == 8:
        fail("invalid destination", c.line)
    let ss = b.reg.bits if b.k == "reg" else b.size
    if ss == 0:
        fail("operation size not specified", c.line)
    if ss >= a.reg.bits:
        fail("source operand must be smaller than the destination", c.line)
    let opc = [0x0f, (0xbe if signed else 0xb6) + (0 if ss == 8 else 1)]
    return spec(c, opc, a.reg.num, b, a.reg.bits, [], [a, b])

func h_movsxd(c, o):
    need_ops(c, "movsxd", o, 2)
    if c.bits != 64 or not is_gpr(o[0]):
        fail("movsxd needs 64-bit mode", c.line)
    return spec(c, [0x63], o[0].reg.num, o[1], o[0].reg.bits, [], [o[0], o[1]])

func h_setcc(c, cc, o):
    need_ops(c, "setcc", o, 1)
    return spec(c, [0x0f, 0x90 + cc], 0, o[0], 8, [], [o[0]])

func h_cmov(c, cc, o):
    need_ops(c, "cmovcc", o, 2)
    if not is_gpr(o[0]):
        fail("invalid operands", c.line)
    return spec(c, [0x0f, 0x40 + cc], o[0].reg.num, o[1], o[0].reg.bits, [], [o[0], o[1]])

func h_bt(c, n, o):
    need_ops(c, "bt", o, 2)
    let a = o[0]
    let b = o[1]
    if b.k == "imm":
        let size = pick_size(c, a, nil)
        if size == 0:
            fail("operation size not specified", c.line)
        return spec(c, [0x0f, 0xba], n + 4, a, size, le(b.v, 1), [a])
    if not is_gpr(b):
        fail("invalid operands", c.line)
    return spec(c, [0x0f, 0xa3 + n * 8], b.reg.num, a, b.reg.bits, [], [b])

func h_rr(c, opc, o, swap):
    # reg, r/m  (swap: r/m, reg)
    need_ops(c, "instruction", o, 2)
    let r = o[1] if swap else o[0]
    let m = o[0] if swap else o[1]
    if not is_gpr(r) or not is_rm(m):
        fail("invalid operands", c.line)
    return spec(c, opc, r.reg.num, m, r.reg.bits, [], [r, m])

func h_sys(c, opc, ext, o, varsz = false):
    need_ops(c, "system instruction", o, 1)
    let osz = 0
    if varsz and is_gpr(o[0]):
        osz = o[0].reg.bits
    return build(c, {opc: opc, regf: ext, rm: o[0], opsz: osz, bregs: []})

func h_str_ops(c, mn):
    let e = SIZED[mn]
    let sz = e[1]
    let out = []
    if sz == 16 and c.bits != 16:
        out.append(0x66)
    elif sz == 32 and c.bits == 16:
        out.append(0x66)
    elif sz == 64:
        if c.bits != 64 and mn != "pushfq" and mn != "popfq":
            fail("'" .. mn .. "' needs 64-bit mode", c.line)
        if mn != "pushfq" and mn != "popfq":
            out.append(0x48)
    out.append(e[0])
    return out

# relative branches ----------------------------------------------------------------------------------------
func rel_bytes(v, n):
    return le(v, n)

func jkey(c):
    return to_string(c.sid) .. ":" .. to_string(c.titer)

func h_jmpcall(c, mn, o):
    need_ops(c, mn, o, 1)
    let a = o[0]
    let isjmp = mn == "jmp"
    if a.k == "far":
        let osz = a.size if a.size > 0 else mode_osz(c)
        if c.bits == 64:
            fail("direct far jumps are not valid in 64-bit mode", c.line)
        let out = []
        if (osz == 16 and c.bits != 16) or (osz == 32 and c.bits == 16):
            out.append(0x66)
        out.append(0xea if isjmp else 0x9a)
        for b in le(a.off_v.v, osz // 8):
            out.append(b)
        for b in le(a.seg_v.v, 2):
            out.append(b)
        return out
    if a.k == "mem" or a.k == "reg":
        if a.k == "reg" and (a.reg.cls != "gpr" or a.reg.bits == 8):
            fail("invalid operand", c.line)
        if a.far:
            let osz = a.size if a.size > 0 else mode_osz(c)
            return build(c, {opc: [0xff], regf: 5 if isjmp else 3, rm: a, opsz: osz, p66: (osz == 16 and c.bits != 16) or (osz == 32 and c.bits == 16), norexw: true})
        let osz = a.reg.bits if a.k == "reg" else (a.size if a.size > 0 else c.bits)
        if osz == 64 and c.bits != 64:
            fail("64-bit operand in non-64-bit mode", c.line)
        if c.bits == 64 and osz != 64:
            fail("only 64-bit indirect jumps and calls are valid in 64-bit mode", c.line)
        return build(c, {opc: [0xff], regf: 4 if isjmp else 2, rm: a, opsz: osz, norexw: true, bregs: []})
    # direct near / short
    let target = a.v
    let w = 2 if c.bits == 16 else 4
    if c.bits == 16 and a.size == 32:
        w = 4
    let pfx = []
    if (w == 4 and c.bits == 16):
        pfx.append(0x66)
    if isjmp:
        let key = jkey(c)
        let prev = c.jsz[key] if has(c.jsz, key) else "short"
        let want = prev
        if a.near:
            want = "near"
        elif a.u:
            want = prev
        elif prev != "near":
            let d = target - (c.here + 2)
            want = "short" if fits8(d) else "near"
        if a.short:
            want = "short"
        c.jsz[key] = want
        if want == "short":
            return cat([0xeb], rel_bytes(target - (c.here + 2), 1))
        let len = len(pfx) + 1 + w
        return cat(pfx, [0xe9], rel_bytes(target - (c.here + len), w))
    let len = len(pfx) + 1 + w
    return cat(pfx, [0xe8], rel_bytes(target - (c.here + len), w))

func h_jcc(c, cc, o):
    need_ops(c, "jcc", o, 1)
    let a = o[0]
    if a.k != "imm":
        fail("invalid operand for a conditional jump", c.line)
    let target = a.v
    let key = jkey(c)
    let prev = c.jsz[key] if has(c.jsz, key) else "short"
    let want = prev
    if a.near:
        want = "near"
    elif a.u:
        want = prev
    elif prev != "near":
        let d = target - (c.here + 2)
        want = "short" if fits8(d) else "near"
    if a.short:
        want = "short"
    c.jsz[key] = want
    if want == "short":
        return cat([0x70 + cc], rel_bytes(target - (c.here + 2), 1))
    let w = 2 if c.bits == 16 else 4
    return cat([0x0f, 0x80 + cc], rel_bytes(target - (c.here + 2 + w), w))

func h_loop(c, op, o):
    need_ops(c, "loop", o, 1)
    return cat([op], rel_bytes(o[0].v - (c.here + 2), 1))

func h_jcxz(c, mn, o):
    need_ops(c, mn, o, 1)
    let want = 16 if mn == "jcxz" else (32 if mn == "jecxz" else 64)
    if (c.bits == 64 and mn == "jcxz") or (c.bits != 64 and mn == "jrcxz"):
        fail("'" .. mn .. "' is not valid in " .. to_string(c.bits) .. "-bit mode", c.line)
    let pfx = []
    if want != c.bits:
        pfx.append(0x67)
    return cat(pfx, [0xe3], rel_bytes(o[0].v - (c.here + len(pfx) + 2), 1))

func h_int(c, o):
    need_ops(c, "int", o, 1)
    return cat([0xcd], le(o[0].v, 1))

func h_ret(c, op, o):
    if len(o) == 0:
        return [op + 1]
    return cat([op], le(o[0].v, 2))

func h_enter(c, o):
    need_ops(c, "enter", o, 2)
    return cat([0xc8], le(o[0].v, 2), le(o[1].v, 1))

func h_bswap(c, o):
    need_ops(c, "bswap", o, 1)
    if not is_gpr(o[0]) or o[0].reg.bits < 32:
        fail("bswap needs a 32 / 64-bit register", c.line)
    return build(c, {opc: [0x0f, 0xc8], opreg: o[0].reg.num, opsz: o[0].reg.bits})

func h_ext(c, extra, opc, o):
    need_ops(c, "instruction", o, 2)
    if not is_gpr(o[0]):
        fail("invalid operands", c.line)
    return build(c, {opc: opc, regf: o[0].reg.num, rm: o[1], opsz: o[0].reg.bits, extra: extra, bregs: bregs_of(o)})

func setup_mnem():
    for nm in ALU:
        let n = ALU[nm]
        MNEM[nm] = (c, o) => h_alu(c, n, o)
    for nm in SHIFT:
        let n = SHIFT[nm]
        MNEM[nm] = (c, o) => h_shift(c, n, o)
    MNEM["mov"] = h_mov
    MNEM["xchg"] = h_xchg
    MNEM["lea"] = h_lea
    MNEM["push"] = h_push
    MNEM["pop"] = h_pop
    MNEM["inc"] = (c, o) => h_incdec(c, 0, o)
    MNEM["dec"] = (c, o) => h_incdec(c, 1, o)
    MNEM["not"] = (c, o) => h_group3(c, 2, o)
    MNEM["neg"] = (c, o) => h_group3(c, 3, o)
    MNEM["mul"] = (c, o) => h_group3(c, 4, o)
    MNEM["div"] = (c, o) => h_group3(c, 6, o)
    MNEM["idiv"] = (c, o) => h_group3(c, 7, o)
    MNEM["imul"] = h_imul
    MNEM["test"] = h_test
    MNEM["shld"] = (c, o) => h_shxd(c, 0xa4, o)
    MNEM["shrd"] = (c, o) => h_shxd(c, 0xac, o)
    MNEM["in"] = (c, o) => h_io(c, "in", o)
    MNEM["out"] = (c, o) => h_io(c, "out", o)
    MNEM["movzx"] = (c, o) => h_movx(c, false, o)
    MNEM["movsx"] = (c, o) => h_movx(c, true, o)
    MNEM["movsxd"] = h_movsxd
    for nm in CC:
        let cc = CC[nm]
        MNEM["j" .. nm] = (c, o) => h_jcc(c, cc, o)
        MNEM["set" .. nm] = (c, o) => h_setcc(c, cc, o)
        MNEM["cmov" .. nm] = (c, o) => h_cmov(c, cc, o)
    MNEM["jmp"] = (c, o) => h_jmpcall(c, "jmp", o)
    MNEM["call"] = (c, o) => h_jmpcall(c, "call", o)
    MNEM["loop"] = (c, o) => h_loop(c, 0xe2, o)
    MNEM["loope"] = (c, o) => h_loop(c, 0xe1, o)
    MNEM["loopz"] = (c, o) => h_loop(c, 0xe1, o)
    MNEM["loopne"] = (c, o) => h_loop(c, 0xe0, o)
    MNEM["loopnz"] = (c, o) => h_loop(c, 0xe0, o)
    MNEM["jcxz"] = (c, o) => h_jcxz(c, "jcxz", o)
    MNEM["jecxz"] = (c, o) => h_jcxz(c, "jecxz", o)
    MNEM["jrcxz"] = (c, o) => h_jcxz(c, "jrcxz", o)
    MNEM["int"] = h_int
    MNEM["ret"] = (c, o) => h_ret(c, 0xc2, o)
    MNEM["retn"] = (c, o) => h_ret(c, 0xc2, o)
    MNEM["retf"] = (c, o) => h_ret(c, 0xca, o)
    MNEM["enter"] = h_enter
    MNEM["bswap"] = h_bswap
    MNEM["bt"] = (c, o) => h_bt(c, 0, o)
    MNEM["bts"] = (c, o) => h_bt(c, 1, o)
    MNEM["btr"] = (c, o) => h_bt(c, 2, o)
    MNEM["btc"] = (c, o) => h_bt(c, 3, o)
    MNEM["bsf"] = (c, o) => h_rr(c, [0x0f, 0xbc], o, false)
    MNEM["bsr"] = (c, o) => h_rr(c, [0x0f, 0xbd], o, false)
    MNEM["xadd"] = (c, o) => h_rr(c, [0x0f, 0xc1], o, true)
    MNEM["cmpxchg"] = (c, o) => h_rr(c, [0x0f, 0xb1], o, true)
    MNEM["popcnt"] = (c, o) => h_ext(c, 0xf3, [0x0f, 0xb8], o)
    MNEM["lzcnt"] = (c, o) => h_ext(c, 0xf3, [0x0f, 0xbd], o)
    MNEM["tzcnt"] = (c, o) => h_ext(c, 0xf3, [0x0f, 0xbc], o)
    MNEM["lgdt"] = (c, o) => h_sys(c, [0x0f, 0x01], 2, o)
    MNEM["lidt"] = (c, o) => h_sys(c, [0x0f, 0x01], 3, o)
    MNEM["sgdt"] = (c, o) => h_sys(c, [0x0f, 0x01], 0, o)
    MNEM["sidt"] = (c, o) => h_sys(c, [0x0f, 0x01], 1, o)
    MNEM["lldt"] = (c, o) => h_sys(c, [0x0f, 0x00], 2, o)
    MNEM["ltr"] = (c, o) => h_sys(c, [0x0f, 0x00], 3, o)
    MNEM["sldt"] = (c, o) => h_sys(c, [0x0f, 0x00], 0, o, true)
    MNEM["str"] = (c, o) => h_sys(c, [0x0f, 0x00], 1, o, true)
    MNEM["verr"] = (c, o) => h_sys(c, [0x0f, 0x00], 4, o)
    MNEM["verw"] = (c, o) => h_sys(c, [0x0f, 0x00], 5, o)
    MNEM["smsw"] = (c, o) => h_sys(c, [0x0f, 0x01], 4, o, true)
    MNEM["lmsw"] = (c, o) => h_sys(c, [0x0f, 0x01], 6, o)
    MNEM["invlpg"] = (c, o) => h_sys(c, [0x0f, 0x01], 7, o)
    MNEM["cmpxchg8b"] = (c, o) => h_sys(c, [0x0f, 0xc7], 1, o)
    MNEM["cmpxchg16b"] = (c, o) => build(c, {opc: [0x0f, 0xc7], regf: 1, rm: o[0], opsz: 64})
setup_mnem()

# ---- SSE / SSE2 (scalar and packed floating point, integer SIMD) --------------------------------------
# name: [mandatory prefix (0: none), opcode, kind, store opcode]; kinds: x = xmm, xmm/m128; xi = with imm8; cx = xmm, r/m32|64; xc = r32|64, xmm/m
const SSE = {
    movaps: [0, [0x0f, 0x28], "x", [0x0f, 0x29]], movups: [0, [0x0f, 0x10], "x", [0x0f, 0x11]],
    movapd: [0x66, [0x0f, 0x28], "x", [0x0f, 0x29]], movupd: [0x66, [0x0f, 0x10], "x", [0x0f, 0x11]],
    movss: [0xf3, [0x0f, 0x10], "x", [0x0f, 0x11]], movsd: [0xf2, [0x0f, 0x10], "x", [0x0f, 0x11]],
    movdqa: [0x66, [0x0f, 0x6f], "x", [0x0f, 0x7f]], movdqu: [0xf3, [0x0f, 0x6f], "x", [0x0f, 0x7f]],
    movlps: [0, [0x0f, 0x12], "x", [0x0f, 0x13]], movhps: [0, [0x0f, 0x16], "x", [0x0f, 0x17]],
    movlpd: [0x66, [0x0f, 0x12], "x", [0x0f, 0x13]], movhpd: [0x66, [0x0f, 0x16], "x", [0x0f, 0x17]],
    andps: [0, [0x0f, 0x54], "x", nil], andpd: [0x66, [0x0f, 0x54], "x", nil], andnps: [0, [0x0f, 0x55], "x", nil], andnpd: [0x66, [0x0f, 0x55], "x", nil],
    orps: [0, [0x0f, 0x56], "x", nil], orpd: [0x66, [0x0f, 0x56], "x", nil], xorps: [0, [0x0f, 0x57], "x", nil], xorpd: [0x66, [0x0f, 0x57], "x", nil],
    ucomiss: [0, [0x0f, 0x2e], "x", nil], ucomisd: [0x66, [0x0f, 0x2e], "x", nil], comiss: [0, [0x0f, 0x2f], "x", nil], comisd: [0x66, [0x0f, 0x2f], "x", nil],
    cvtss2sd: [0xf3, [0x0f, 0x5a], "x", nil], cvtsd2ss: [0xf2, [0x0f, 0x5a], "x", nil], cvtps2pd: [0, [0x0f, 0x5a], "x", nil], cvtpd2ps: [0x66, [0x0f, 0x5a], "x", nil],
    cvtsi2ss: [0xf3, [0x0f, 0x2a], "cx", nil], cvtsi2sd: [0xf2, [0x0f, 0x2a], "cx", nil],
    cvttss2si: [0xf3, [0x0f, 0x2c], "xc", nil], cvttsd2si: [0xf2, [0x0f, 0x2c], "xc", nil], cvtss2si: [0xf3, [0x0f, 0x2d], "xc", nil], cvtsd2si: [0xf2, [0x0f, 0x2d], "xc", nil],
    pxor: [0x66, [0x0f, 0xef], "x", nil], por: [0x66, [0x0f, 0xeb], "x", nil], pand: [0x66, [0x0f, 0xdb], "x", nil], pandn: [0x66, [0x0f, 0xdf], "x", nil],
    paddb: [0x66, [0x0f, 0xfc], "x", nil], paddw: [0x66, [0x0f, 0xfd], "x", nil], paddd: [0x66, [0x0f, 0xfe], "x", nil], paddq: [0x66, [0x0f, 0xd4], "x", nil],
    psubb: [0x66, [0x0f, 0xf8], "x", nil], psubw: [0x66, [0x0f, 0xf9], "x", nil], psubd: [0x66, [0x0f, 0xfa], "x", nil], psubq: [0x66, [0x0f, 0xfb], "x", nil],
    pcmpeqb: [0x66, [0x0f, 0x74], "x", nil], pcmpeqw: [0x66, [0x0f, 0x75], "x", nil], pcmpeqd: [0x66, [0x0f, 0x76], "x", nil],
    pmuludq: [0x66, [0x0f, 0xf4], "x", nil], pmullw: [0x66, [0x0f, 0xd5], "x", nil], pmaddwd: [0x66, [0x0f, 0xf5], "x", nil],
    punpcklbw: [0x66, [0x0f, 0x60], "x", nil], punpcklwd: [0x66, [0x0f, 0x61], "x", nil], punpckldq: [0x66, [0x0f, 0x62], "x", nil], punpcklqdq: [0x66, [0x0f, 0x6c], "x", nil],
    pshufd: [0x66, [0x0f, 0x70], "xi", nil], pshuflw: [0xf2, [0x0f, 0x70], "xi", nil], pshufhw: [0xf3, [0x0f, 0x70], "xi", nil], shufps: [0, [0x0f, 0xc6], "xi", nil], shufpd: [0x66, [0x0f, 0xc6], "xi", nil]}
const SSE_ARITH = {add: 0x58, mul: 0x59, sub: 0x5c, min: 0x5d, div: 0x5e, max: 0x5f, sqrt: 0x51}
func setup_sse():
    for nm in SSE_ARITH:
        let op = SSE_ARITH[nm]
        SSE[nm .. "ps"] = [0, [0x0f, op], "x", nil]
        SSE[nm .. "pd"] = [0x66, [0x0f, op], "x", nil]
        SSE[nm .. "ss"] = [0xf3, [0x0f, op], "x", nil]
        SSE[nm .. "sd"] = [0xf2, [0x0f, op], "x", nil]
setup_sse()

func is_xmm(o):
    return o.k == "reg" and o.reg.cls == "xmm" and o.reg.num < 16

func h_sse(c, mn, o):
    let e = SSE[mn]
    let pre = e[0] if e[0] != 0 else nil
    let kind = e[2]
    if kind == "x" or kind == "xi":
        need_ops(c, mn, o, 2 if kind == "x" else 3, 3 if kind == "xi" else 2)
        let imm = []
        if kind == "xi":
            imm = le(o[2].v, 1)
        if is_xmm(o[0]) and (is_xmm(o[1]) or o[1].k == "mem"):
            return build(c, {opc: e[1], regf: o[0].reg.num, rm: o[1], opsz: 0, extra: pre, imm: imm})
        if o[0].k == "mem" and is_xmm(o[1]) and e[3] != nil:
            return build(c, {opc: e[3], regf: o[1].reg.num, rm: o[0], opsz: 0, extra: pre})
        fail("invalid operands for " .. mn, c.line)
    need_ops(c, mn, o, 2)
    if kind == "cx":
        if not is_xmm(o[0]):
            fail("invalid operands for " .. mn, c.line)
        let sz = o[1].reg.bits if o[1].k == "reg" else o[1].size
        if sz != 32 and sz != 64:
            fail("operation size not specified", c.line)
        return build(c, {opc: e[1], regf: o[0].reg.num, rm: o[1], opsz: 64 if sz == 64 else 0, extra: pre})
    if not (is_gpr(o[0]) and (is_xmm(o[1]) or o[1].k == "mem")) or o[0].reg.bits < 32:
        fail("invalid operands for " .. mn, c.line)
    return build(c, {opc: e[1], regf: o[0].reg.num, rm: o[1], opsz: 64 if o[0].reg.bits == 64 else 0, extra: pre})

func h_movdq(c, mn, o):
    need_ops(c, mn, o, 2)
    let a = o[0]
    let b = o[1]
    let wide = mn == "movq"
    if is_xmm(a) and (is_gpr(b) or (b.k == "mem" and not (wide and b.size != 32 and b.size != 0 and false))):
        if is_gpr(b):
            let sz = b.reg.bits
            if (wide and sz != 64) or (not wide and sz != 32):
                fail("invalid operand size for " .. mn, c.line)
            return build(c, {opc: [0x0f, 0x6e], regf: a.reg.num, rm: b, opsz: 64 if wide else 0, extra: 0x66})
        if wide:
            return build(c, {opc: [0x0f, 0x7e], regf: a.reg.num, rm: b, opsz: 0, extra: 0xf3})
        return build(c, {opc: [0x0f, 0x6e], regf: a.reg.num, rm: b, opsz: 0, extra: 0x66})
    if is_xmm(a) and is_xmm(b):
        if not wide:
            fail("invalid operands for movd", c.line)
        return build(c, {opc: [0x0f, 0x7e], regf: a.reg.num, rm: b, opsz: 0, extra: 0xf3})
    if is_xmm(b) and (is_gpr(a) or a.k == "mem"):
        if is_gpr(a):
            let sz = a.reg.bits
            if (wide and sz != 64) or (not wide and sz != 32):
                fail("invalid operand size for " .. mn, c.line)
            return build(c, {opc: [0x0f, 0x7e], regf: b.reg.num, rm: a, opsz: 64 if wide else 0, extra: 0x66})
        if wide:
            return build(c, {opc: [0x0f, 0xd6], regf: b.reg.num, rm: a, opsz: 0, extra: 0x66})
        return build(c, {opc: [0x0f, 0x7e], regf: b.reg.num, rm: a, opsz: 0, extra: 0x66})
    fail("invalid operands for " .. mn, c.line)

func setup_sse_mnem():
    for nm in SSE:
        MNEM[nm] = (c, o) => h_sse(c, nm, o)
    MNEM["movd"] = (c, o) => h_movdq(c, "movd", o)
    MNEM["movq"] = (c, o) => h_movdq(c, "movq", o)
    # movsd / cmpsd are also string instructions: no operands means the string form
    let sse_movsd = MNEM["movsd"]
    MNEM["movsd"] = (c, o) => (h_str_ops(c, "movsd") if len(o) == 0 else sse_movsd(c, o))
setup_sse_mnem()

# ---- SSE3 / SSSE3 / SSE4 / AES / PCLMUL and the rest of SSE2: table-driven -----------------------------
# "name prefix map opcode kind": prefix 66 f2 f3 or -; map 0f / 0f38 / 0f3a; kinds as for SSE (x, xi, cx, xc) -- a capital X / XI
# marks an instruction whose VEX form has no second source (vmovaps xmm1, xmm2)
const SIMD_TABLE = [
    "paddsb 66 0f ec x", "paddsw 66 0f ed x", "paddusb 66 0f dc x", "paddusw 66 0f dd x", "psubsb 66 0f e8 x", "psubsw 66 0f e9 x", "psubusb 66 0f d8 x", "psubusw 66 0f d9 x",
    "pcmpgtb 66 0f 64 x", "pcmpgtw 66 0f 65 x", "pcmpgtd 66 0f 66 x", "packsswb 66 0f 63 x", "packssdw 66 0f 6b x", "packuswb 66 0f 67 x",
    "punpckhbw 66 0f 68 x", "punpckhwd 66 0f 69 x", "punpckhdq 66 0f 6a x", "punpckhqdq 66 0f 6d x",
    "pmulhw 66 0f e5 x", "pmulhuw 66 0f e4 x", "pavgb 66 0f e0 x", "pavgw 66 0f e3 x", "pmaxub 66 0f de x", "pmaxsw 66 0f ee x", "pminub 66 0f da x", "pminsw 66 0f ea x", "psadbw 66 0f f6 x",
    "psllw 66 0f f1 x", "pslld 66 0f f2 x", "psllq 66 0f f3 x", "psrlw 66 0f d1 x", "psrld 66 0f d2 x", "psrlq 66 0f d3 x", "psraw 66 0f e1 x", "psrad 66 0f e2 x",
    "movmskps - 0f 50 xc", "movmskpd 66 0f 50 xc", "pmovmskb 66 0f d7 xc",
    "cmpps - 0f c2 xi", "cmppd 66 0f c2 xi", "cmpss f3 0f c2 xi", "cmpsd f2 0f c2 xi",
    "unpcklps - 0f 14 x", "unpckhps - 0f 15 x", "unpcklpd 66 0f 14 x", "unpckhpd 66 0f 15 x", "movhlps - 0f 12 x", "movlhps - 0f 16 x",
    "cvtdq2ps - 0f 5b X", "cvtps2dq 66 0f 5b X", "cvttps2dq f3 0f 5b X", "cvtdq2pd f3 0f e6 X", "cvttpd2dq 66 0f e6 X", "cvtpd2dq f2 0f e6 X",
    "rcpps - 0f 53 X", "rcpss f3 0f 53 x", "rsqrtps - 0f 52 X", "rsqrtss f3 0f 52 x",
    "movddup f2 0f 12 X", "movshdup f3 0f 16 X", "movsldup f3 0f 12 X", "lddqu f2 0f f0 X",
    "addsubps f2 0f d0 x", "addsubpd 66 0f d0 x", "haddps f2 0f 7c x", "haddpd 66 0f 7c x", "hsubps f2 0f 7d x", "hsubpd 66 0f 7d x",
    "pshufb 66 0f38 00 x", "phaddw 66 0f38 01 x", "phaddd 66 0f38 02 x", "phaddsw 66 0f38 03 x", "pmaddubsw 66 0f38 04 x", "phsubw 66 0f38 05 x", "phsubd 66 0f38 06 x", "phsubsw 66 0f38 07 x",
    "psignb 66 0f38 08 x", "psignw 66 0f38 09 x", "psignd 66 0f38 0a x", "pmulhrsw 66 0f38 0b x", "pabsb 66 0f38 1c X", "pabsw 66 0f38 1d X", "pabsd 66 0f38 1e X",
    "palignr 66 0f3a 0f xi",
    "pmuldq 66 0f38 28 x", "pcmpeqq 66 0f38 29 x", "packusdw 66 0f38 2b x", "pcmpgtq 66 0f38 37 x",
    "pmovsxbw 66 0f38 20 X", "pmovsxbd 66 0f38 21 X", "pmovsxbq 66 0f38 22 X", "pmovsxwd 66 0f38 23 X", "pmovsxwq 66 0f38 24 X", "pmovsxdq 66 0f38 25 X",
    "pmovzxbw 66 0f38 30 X", "pmovzxbd 66 0f38 31 X", "pmovzxbq 66 0f38 32 X", "pmovzxwd 66 0f38 33 X", "pmovzxwq 66 0f38 34 X", "pmovzxdq 66 0f38 35 X",
    "pmulld 66 0f38 40 x", "phminposuw 66 0f38 41 X", "pminsb 66 0f38 38 x", "pminsd 66 0f38 39 x", "pminuw 66 0f38 3a x", "pminud 66 0f38 3b x",
    "pmaxsb 66 0f38 3c x", "pmaxsd 66 0f38 3d x", "pmaxuw 66 0f38 3e x", "pmaxud 66 0f38 3f x", "ptest 66 0f38 17 X", "movntdqa 66 0f38 2a X",
    "roundps 66 0f3a 08 Xi", "roundpd 66 0f3a 09 Xi", "roundss 66 0f3a 0a xi", "roundsd 66 0f3a 0b xi", "blendps 66 0f3a 0c xi", "blendpd 66 0f3a 0d xi", "pblendw 66 0f3a 0e xi",
    "dpps 66 0f3a 40 xi", "dppd 66 0f3a 41 xi", "mpsadbw 66 0f3a 42 xi", "pclmulqdq 66 0f3a 44 xi", "insertps 66 0f3a 21 xi",
    "pcmpestrm 66 0f3a 60 Xi", "pcmpestri 66 0f3a 61 Xi", "pcmpistrm 66 0f3a 62 Xi", "pcmpistri 66 0f3a 63 Xi",
    "aesenc 66 0f38 dc x", "aesenclast 66 0f38 dd x", "aesdec 66 0f38 de x", "aesdeclast 66 0f38 df x", "aesimc 66 0f38 db X", "aeskeygenassist 66 0f3a df Xi",
    "sha1rnds4 - 0f3a cc Xi", "sha1nexte - 0f38 c8 X", "sha1msg1 - 0f38 c9 X", "sha1msg2 - 0f38 ca X", "sha256msg1 - 0f38 cc X", "sha256msg2 - 0f38 cd X"]
# the instructions of the base SSE table whose VEX form takes no second source
const VEX_TWO = ["movaps", "movups", "movapd", "movupd", "movdqa", "movdqu", "ucomiss", "ucomisd", "comiss", "comisd", "cvtps2pd", "sqrtps", "sqrtpd", "pshufd", "pshuflw", "pshufhw"]
# instructions without a VEX form
const NO_VEX = ["sha1rnds4", "sha1nexte", "sha1msg1", "sha1msg2", "sha256msg1", "sha256msg2", "cvtpd2ps"]
let VEX_TWO_SET = {}
for nm in VEX_TWO:
    VEX_TWO_SET[nm] = true
func setup_simd():
    for line in SIMD_TABLE:
        let p = line.split(" ")
        let pre = 0 if p[1] == "-" else parse_num("0x" .. p[1])
        let opc = [0x0f] if p[2] == "0f" else [0x0f, 0x38 if p[2] == "0f38" else 0x3a]
        opc.append(parse_num("0x" .. p[3]))
        let kind = p[4].lower()
        SSE[p[0]] = [pre, opc, kind, nil]
        if p[4].starts_with("X"):
            VEX_TWO_SET[p[0]] = true
    # movntps / movntdq are stores only
    SSE["movntps"] = [0, [0x0f, 0x2b], "x", nil]
    SSE["movntdq"] = [0x66, [0x0f, 0xe7], "x", nil]
    SSE["movntpd"] = [0x66, [0x0f, 0x2b], "x", nil]
    # cmpeqps ...: the comparison predicates
    let preds = ["eq", "lt", "le", "unord", "neq", "nlt", "nle", "ord"]
    for pi in range(8):
        for sfx in ["ps", "pd", "ss", "sd"]:
            SSE["cmp" .. preds[pi] .. sfx] = [0 if sfx == "ps" else (0x66 if sfx == "pd" else (0xf3 if sfx == "ss" else 0xf2)), [0x0f, 0xc2], "x", nil, pi]
setup_simd()

func is_vec(o):
    return o.k == "reg" and (o.reg.cls == "xmm" or o.reg.cls == "ymm") and o.reg.num < 16
func is_ymm(o):
    return o.k == "reg" and o.reg.cls == "ymm" and o.reg.num < 16

# legacy: store-only moves, predicate compares, immediate shifts, extract / insert, blendv and the implicit-xmm0 forms
func h_sse2(c, mn, o):
    let e = SSE[mn]
    if len(e) > 4:
        # cmpeqps xmm1, xmm2 == cmpps xmm1, xmm2, 0
        need_ops(c, mn, o, 2)
        if is_xmm(o[0]) and (is_xmm(o[1]) or o[1].k == "mem"):
            return build(c, {opc: e[1], regf: o[0].reg.num, rm: o[1], opsz: 0, extra: e[0] if e[0] != 0 else nil, imm: [e[4]]})
        fail("invalid operands for " .. mn, c.line)
    if mn == "movntps" or mn == "movntpd" or mn == "movntdq":
        need_ops(c, mn, o, 2)
        if o[0].k == "mem" and is_xmm(o[1]):
            return build(c, {opc: e[1], regf: o[1].reg.num, rm: o[0], opsz: 0, extra: e[0] if e[0] != 0 else nil})
        fail("invalid operands for " .. mn, c.line)
    return h_sse(c, mn, o)

const PSHIFT = {psllw: [0xf1, 0x71, 6], pslld: [0xf2, 0x72, 6], psllq: [0xf3, 0x73, 6], psrlw: [0xd1, 0x71, 2], psrld: [0xd2, 0x72, 2], psrlq: [0xd3, 0x73, 2],
                psraw: [0xe1, 0x71, 4], psrad: [0xe2, 0x72, 4], psrldq: [0, 0x73, 3], pslldq: [0, 0x73, 7]}
func h_pshift(c, mn, o):
    need_ops(c, mn, o, 2)
    let e = PSHIFT[mn]
    if o[1].k == "imm":
        if not is_xmm(o[0]):
            fail("invalid operands for " .. mn, c.line)
        return build(c, {opc: [0x0f, e[1]], regf: e[2], rm: o[0], opsz: 0, extra: 0x66, imm: le(o[1].v, 1)})
    if e[0] == 0:
        fail("invalid operands for " .. mn, c.line)
    return h_sse(c, mn, o)

# pextrb/w/d/q, pinsrb/w/d/q, extractps
func h_pextr(c, mn, o):
    need_ops(c, mn, o, 3)
    let sz = {pextrb: 8, pextrw: 16, pextrd: 32, pextrq: 64, extractps: 32}[mn]
    if not is_xmm(o[1]) or o[2].k != "imm":
        fail("invalid operands for " .. mn, c.line)
    let opc = {pextrb: [0x0f, 0x3a, 0x14], pextrw: [0x0f, 0x3a, 0x15], pextrd: [0x0f, 0x3a, 0x16], pextrq: [0x0f, 0x3a, 0x16], extractps: [0x0f, 0x3a, 0x17]}[mn]
    if mn == "pextrw" and is_gpr(o[0]):
        return build(c, {opc: [0x0f, 0xc5], regf: o[0].reg.num, rm: o[1], opsz: 0, extra: 0x66, imm: le(o[2].v, 1)})
    return build(c, {opc: opc, regf: o[1].reg.num, rm: o[0], opsz: 64 if sz == 64 else 0, extra: 0x66, imm: le(o[2].v, 1)})

func h_pinsr(c, mn, o):
    need_ops(c, mn, o, 3)
    if not is_xmm(o[0]) or o[2].k != "imm":
        fail("invalid operands for " .. mn, c.line)
    let opc = {pinsrb: [0x0f, 0x3a, 0x20], pinsrw: [0x0f, 0xc4], pinsrd: [0x0f, 0x3a, 0x22], pinsrq: [0x0f, 0x3a, 0x22]}[mn]
    return build(c, {opc: opc, regf: o[0].reg.num, rm: o[1], opsz: 64 if mn == "pinsrq" else 0, extra: 0x66, imm: le(o[2].v, 1)})

# blendvps / blendvpd / pblendvb xmm1, xmm2/m128, xmm0  and  sha256rnds2 xmm1, xmm2/m128, xmm0
func h_blendv(c, mn, o):
    need_ops(c, mn, o, 2, 3)
    if len(o) == 3 and not (o[2].k == "reg" and o[2].reg.name == "xmm0"):
        fail("the third operand of " .. mn .. " must be xmm0", c.line)
    if not (is_xmm(o[0]) and (is_xmm(o[1]) or o[1].k == "mem")):
        fail("invalid operands for " .. mn, c.line)
    let e = {blendvps: [0x66, [0x0f, 0x38, 0x14]], blendvpd: [0x66, [0x0f, 0x38, 0x15]], pblendvb: [0x66, [0x0f, 0x38, 0x10]], sha256rnds2: [0, [0x0f, 0x38, 0xcb]]}[mn]
    return build(c, {opc: e[1], regf: o[0].reg.num, rm: o[1], opsz: 0, extra: e[0] if e[0] != 0 else nil})

func h_sha1rnds4(c, o):
    need_ops(c, "sha1rnds4", o, 3)
    return build(c, {opc: [0x0f, 0x3a, 0xcc], regf: o[0].reg.num, rm: o[1], opsz: 0, imm: le(o[2].v, 1)})

func setup_simd_mnem():
    for nm in SSE:
        if not has(MNEM, nm):
            MNEM[nm] = (c, o) => h_sse2(c, nm, o)
    MNEM["movntps"] = (c, o) => h_sse2(c, "movntps", o)
    MNEM["movntpd"] = (c, o) => h_sse2(c, "movntpd", o)
    MNEM["movntdq"] = (c, o) => h_sse2(c, "movntdq", o)
    for nm in PSHIFT:
        MNEM[nm] = (c, o) => h_pshift(c, nm, o)
    for nm in ["pextrb", "pextrw", "pextrd", "pextrq", "extractps"]:
        MNEM[nm] = (c, o) => h_pextr(c, nm, o)
    for nm in ["pinsrb", "pinsrw", "pinsrd", "pinsrq"]:
        MNEM[nm] = (c, o) => h_pinsr(c, nm, o)
    for nm in ["blendvps", "blendvpd", "pblendvb", "sha256rnds2"]:
        MNEM[nm] = (c, o) => h_blendv(c, nm, o)
    MNEM["sha1rnds4"] = (c, o) => h_sha1rnds4(c, o)
    let sse_cmpsd = MNEM["cmpsd"]
    MNEM["cmpsd"] = (c, o) => (h_str_ops(c, "cmpsd") if len(o) == 0 else sse_cmpsd(c, o))
setup_simd_mnem()

# ---- VEX (AVX / AVX2 / FMA / BMI) ---------------------------------------------------------------------
# sp: map (1: 0f, 2: 0f38, 3: 0f3a), pp (0 none, 1 66, 2 f3, 3 f2), w, l, vvvv (register number, 0 unused), opc (one byte),
#     regf, rm, imm (bytes)
func build_vex(c, sp):
    let regf = sp.regf if sp.regf != nil else 0
    let m = modrm(c, regf, sp.rm) if sp.rm != nil else nil
    let vv = sp.vvvv if sp.vvvv != nil else 0
    let w = sp.w if sp.w != nil else 0
    let l = sp.l if sp.l != nil else 0
    if c.bits != 64 and (vv >= 8 or regf >= 8):
        fail("registers 8-15 need 64-bit mode", c.line)
    let r = (regf >> 3) & 1
    let x = m.x if m != nil else 0
    let b = m.bb if m != nil else 0
    let out = []
    let sg = sp.rm.seg if sp.rm != nil and sp.rm.k == "mem" else nil
    if sg != nil:
        out.append(SEGPFX[sg])
    if m != nil and m.ad != 0 and m.ad != c.bits:
        out.append(0x67)
    let nv = (~vv) & 15
    if x == 0 and b == 0 and w == 0 and sp.map == 1:
        out.append(0xc5)
        out.append(((1 - r) << 7) | (nv << 3) | (l << 2) | sp.pp)
    else:
        out.append(0xc4)
        out.append(((1 - r) << 7) | ((1 - x) << 6) | ((1 - b) << 5) | sp.map)
        out.append((w << 7) | (nv << 3) | (l << 2) | sp.pp)
    out.append(sp.opc)
    let mpos = len(out)
    if m != nil:
        for q in m.b:
            out.append(q)
    for q in (sp.imm if sp.imm != nil else []):
        out.append(q)
    if m != nil and m.rip >= 0:
        let end = c.here + len(out)
        let rel = m.target - end
        for k in range(4):
            out[mpos + 1 + k] = (rel >> (8 * k)) & 255
    return out

const PPNUM = {0: 0, 0x66: 1, 0xf3: 2, 0xf2: 3}
func vl(o):
    for q in o:
        if is_ymm(q):
            return 1
    return 0

# AVX forms derived from the SSE tables: v + name
func h_vex_sse(c, base, o):
    let e = SSE[base]
    let kind = e[2]
    let two = has(VEX_TWO_SET, base)
    let pp = PPNUM[e[0]]
    let opc = e[1]
    let map = 1 if len(opc) == 2 else (2 if opc[1] == 0x38 else 3)
    let last = opc[len(opc) - 1]
    let imm = []
    let scalar = (not base.starts_with("p")) and (base.ends_with("ss") or base.ends_with("sd"))
    if len(e) > 4:
        # vcmpeqps: predicate in the name
        need_ops(c, "v" .. base, o, 3)
        return build_vex(c, {map: 1, pp: pp, opc: 0xc2, regf: o[0].reg.num, vvvv: o[1].reg.num, rm: o[2], l: vl(o), imm: [e[4]]})
    if kind == "xc":
        need_ops(c, "v" .. base, o, 2)
        return build_vex(c, {map: map, pp: pp, opc: last, regf: o[0].reg.num, rm: o[1], l: vl(o), w: 1 if (o[0].reg.bits == 64 and base.starts_with("cvt")) else 0})
    if kind == "cx":
        need_ops(c, "v" .. base, o, 3)
        let sz = o[2].reg.bits if o[2].k == "reg" else o[2].size
        if sz != 32 and sz != 64:
            fail("operation size not specified", c.line)
        return build_vex(c, {map: map, pp: pp, opc: last, regf: o[0].reg.num, vvvv: o[1].reg.num, rm: o[2], w: 1 if sz == 64 else 0})
    let has_imm = kind == "xi"
    let n = 2 if two else 3
    if has_imm:
        n += 1
    # stores of the move family
    if e[3] != nil and o[0].k == "mem" and len(o) == 2:
        return build_vex(c, {map: 1, pp: pp, opc: e[3][1], regf: o[1].reg.num, rm: o[0], l: vl(o)})
    if base == "movss" or base == "movsd":
        if len(o) == 2:
            return build_vex(c, {map: 1, pp: pp, opc: 0x10 if o[1].k == "mem" else 0x10, regf: o[0].reg.num, rm: o[1], l: 0}) if o[0].k == "reg" else build_vex(c, {map: 1, pp: pp, opc: 0x11, regf: o[1].reg.num, rm: o[0], l: 0})
    if base == "movlps" or base == "movhps" or base == "movlpd" or base == "movhpd":
        if len(o) == 2:
            return build_vex(c, {map: 1, pp: pp, opc: e[3][1], regf: o[1].reg.num, rm: o[0]})
    need_ops(c, "v" .. base, o, n)
    if has_imm:
        imm = le(o[n - 1].v, 1)
    if not is_vec(o[0]):
        fail("invalid operands for v" .. base, c.line)
    if two:
        return build_vex(c, {map: map, pp: pp, opc: last, regf: o[0].reg.num, rm: o[1], l: vl(o), imm: imm})
    if not is_vec(o[1]):
        fail("invalid operands for v" .. base, c.line)
    return build_vex(c, {map: map, pp: pp, opc: last, regf: o[0].reg.num, vvvv: o[1].reg.num, rm: o[2], l: 0 if scalar else vl(o), imm: imm})

# explicit VEX instructions: name -> [pp, map, opcode, W, form]
# forms: rvm (reg, vvvv, r/m), rm (reg, r/m), rvmi, rmi, mr (store: r/m, reg), vmi (vvvv=dest, r/m, imm: shifts), rvmr (blend with is4 register),
#        rvmx (rvm, r/m is xmm/m128: shifts by xmm count), rmx (reg, xmm/m: broadcast), rvmi_x (insert 128), mri_x (extract 128), rvm_mask, mvr (masked store)
const VEXT = {
    vpermilps: [1, 2, 0x0c, 0, "rvm"], vpermilpd: [1, 2, 0x0d, 0, "rvm"], vpermd: [1, 2, 0x36, 0, "rvm"], vpermps: [1, 2, 0x16, 0, "rvm"],
    vpermq: [1, 3, 0x00, 1, "rmi"], vpermpd: [1, 3, 0x01, 1, "rmi"], vperm2f128: [1, 3, 0x06, 0, "rvmi"], vperm2i128: [1, 3, 0x46, 0, "rvmi"],
    vpblendd: [1, 3, 0x02, 0, "rvmi"], vblendvps: [1, 3, 0x4a, 0, "rvmr"], vblendvpd: [1, 3, 0x4b, 0, "rvmr"], vpblendvb: [1, 3, 0x4c, 0, "rvmr"],
    vpsllvd: [1, 2, 0x47, 0, "rvm"], vpsllvq: [1, 2, 0x47, 1, "rvm"], vpsrlvd: [1, 2, 0x45, 0, "rvm"], vpsrlvq: [1, 2, 0x45, 1, "rvm"], vpsravd: [1, 2, 0x46, 0, "rvm"],
    vtestps: [1, 2, 0x0e, 0, "rm"], vtestpd: [1, 2, 0x0f, 0, "rm"],
    vbroadcastss: [1, 2, 0x18, 0, "rmx"], vbroadcastsd: [1, 2, 0x19, 0, "rmx"], vbroadcastf128: [1, 2, 0x1a, 0, "rm"], vbroadcasti128: [1, 2, 0x5a, 0, "rm"],
    vpbroadcastb: [1, 2, 0x78, 0, "rmx"], vpbroadcastw: [1, 2, 0x79, 0, "rmx"], vpbroadcastd: [1, 2, 0x58, 0, "rmx"], vpbroadcastq: [1, 2, 0x59, 0, "rmx"],
    vinsertf128: [1, 3, 0x18, 0, "rvmi_x"], vinserti128: [1, 3, 0x38, 0, "rvmi_x"], vextractf128: [1, 3, 0x19, 0, "mri_x"], vextracti128: [1, 3, 0x39, 0, "mri_x"],
    vmaskmovps: [1, 2, 0x2c, 0, "rvm_mask"], vmaskmovpd: [1, 2, 0x2d, 0, "rvm_mask"], vpmaskmovd: [1, 2, 0x8c, 0, "rvm_mask"], vpmaskmovq: [1, 2, 0x8c, 1, "rvm_mask"],
    vcvtph2ps: [1, 2, 0x13, 0, "rmx"], vcvtps2ph: [1, 3, 0x1d, 0, "mri_x"],
    vpsllw: [1, 1, 0xf1, 0, "shift"], vpslld: [1, 1, 0xf2, 0, "shift"], vpsllq: [1, 1, 0xf3, 0, "shift"], vpsrlw: [1, 1, 0xd1, 0, "shift"], vpsrld: [1, 1, 0xd2, 0, "shift"],
    vpsrlq: [1, 1, 0xd3, 0, "shift"], vpsraw: [1, 1, 0xe1, 0, "shift"], vpsrad: [1, 1, 0xe2, 0, "shift"], vpsrldq: [1, 1, 0x73, 0, "shiftimm"], vpslldq: [1, 1, 0x73, 0, "shiftimm"],
    vpmovmskb: [1, 1, 0xd7, 0, "gx"], vmovmskps: [0, 1, 0x50, 0, "gx"], vmovmskpd: [1, 1, 0x50, 0, "gx"],
    vcvtpd2ps: [1, 1, 0x5a, 0, "rmcvt"], vcvttpd2dq: [1, 1, 0xe6, 0, "rmcvt"], vcvtpd2dq: [3, 1, 0xe6, 0, "rmcvt"]}
const SHIFT_IMM = {vpsllw: [0x71, 6], vpslld: [0x72, 6], vpsllq: [0x73, 6], vpsrlw: [0x71, 2], vpsrld: [0x72, 2], vpsrlq: [0x73, 2], vpsraw: [0x71, 4], vpsrad: [0x72, 4], vpsrldq: [0x73, 3], vpslldq: [0x73, 7]}

func h_vex_x(c, mn, o):
    let e = VEXT[mn]
    let pp = e[0]
    let f = e[4]
    let w = e[3]
    let mk = e[1]
    let opc = e[2]
    if f == "rvm" and (mn == "vpermilps" or mn == "vpermilpd") and len(o) == 3 and o[2].k == "imm":
        return build_vex(c, {map: 3, pp: 1, opc: 0x04 if mn == "vpermilps" else 0x05, regf: o[0].reg.num, rm: o[1], l: vl(o), imm: le(o[2].v, 1)})
    if f == "rvm" or f == "rvmi":
        need_ops(c, mn, o, 3 if f == "rvm" else 4)
        let imm = le(o[3].v, 1) if f == "rvmi" else []
        return build_vex(c, {map: mk, pp: pp, opc: opc, w: w, regf: o[0].reg.num, vvvv: o[1].reg.num, rm: o[2], l: vl(o), imm: imm})
    if f == "rm" or f == "rmx":
        need_ops(c, mn, o, 2)
        return build_vex(c, {map: mk, pp: pp, opc: opc, w: w, regf: o[0].reg.num, rm: o[1], l: 1 if is_ymm(o[0]) else 0})
    if f == "rmi":
        need_ops(c, mn, o, 3)
        return build_vex(c, {map: mk, pp: pp, opc: opc, w: w, regf: o[0].reg.num, rm: o[1], l: vl(o), imm: le(o[2].v, 1)})
    if f == "rmcvt":
        need_ops(c, mn, o, 2)
        # the source size picks the form: vcvtpd2ps xmm1, ymm2/m256 (L=1) or xmm2/m128 (L=0)
        let l = 1 if (is_ymm(o[1]) or (o[1].k == "mem" and o[1].size == 256)) else 0
        return build_vex(c, {map: mk, pp: pp, opc: opc, w: w, regf: o[0].reg.num, rm: o[1], l: l})
    if f == "rvmr":
        need_ops(c, mn, o, 4)
        return build_vex(c, {map: mk, pp: pp, opc: opc, w: w, regf: o[0].reg.num, vvvv: o[1].reg.num, rm: o[2], l: vl(o), imm: [o[3].reg.num << 4]})
    if f == "rvmi_x":
        need_ops(c, mn, o, 4)
        return build_vex(c, {map: mk, pp: pp, opc: opc, w: w, regf: o[0].reg.num, vvvv: o[1].reg.num, rm: o[2], l: 1, imm: le(o[3].v, 1)})
    if f == "mri_x":
        need_ops(c, mn, o, 3)
        return build_vex(c, {map: mk, pp: pp, opc: opc, w: w, regf: o[1].reg.num, rm: o[0], l: 1 if is_ymm(o[1]) else 0, imm: le(o[2].v, 1)})
    if f == "rvm_mask":
        need_ops(c, mn, o, 3)
        if o[0].k == "mem":
            return build_vex(c, {map: mk, pp: pp, opc: opc + 2, w: w, regf: o[2].reg.num, vvvv: o[1].reg.num, rm: o[0], l: vl(o)})
        return build_vex(c, {map: mk, pp: pp, opc: opc, w: w, regf: o[0].reg.num, vvvv: o[1].reg.num, rm: o[2], l: vl(o)})
    if f == "shift":
        need_ops(c, mn, o, 3)
        if o[2].k == "imm":
            if o[1].k != "reg":
                fail("a memory source needs EVEX", c.line)
            let si = SHIFT_IMM[mn]
            return build_vex(c, {map: 1, pp: 1, opc: si[0], regf: si[1], vvvv: o[0].reg.num, rm: o[1], l: vl(o), imm: le(o[2].v, 1)})
        return build_vex(c, {map: 1, pp: 1, opc: opc, regf: o[0].reg.num, vvvv: o[1].reg.num, rm: o[2], l: vl(o)})
    if f == "shiftimm":
        need_ops(c, mn, o, 3)
        if o[1].k != "reg":
            fail("a memory source needs EVEX", c.line)
        let si = SHIFT_IMM[mn]
        return build_vex(c, {map: 1, pp: 1, opc: si[0], regf: si[1], vvvv: o[0].reg.num, rm: o[1], l: vl(o), imm: le(o[2].v, 1)})
    if f == "gx":
        need_ops(c, mn, o, 2)
        return build_vex(c, {map: 1, pp: pp, opc: opc, regf: o[0].reg.num, rm: o[1], l: vl(o)})
    fail("internal: bad VEX form", c.line)

# vfmadd132ps ... : name = vf + {madd, msub, nmadd, nmsub} + {132, 213, 231} + {ps, pd, ss, sd}; maddsub / msubadd have no scalar form
func h_fma(c, mn, o, opc, w, scalar):
    need_ops(c, mn, o, 3)
    return build_vex(c, {map: 2, pp: 1, opc: opc, w: w, regf: o[0].reg.num, vvvv: o[1].reg.num, rm: o[2], l: 0 if scalar else vl(o)})

func h_vmov_dq(c, mn, o):
    need_ops(c, mn, o, 2)
    let a = o[0]
    let b = o[1]
    let wide = mn == "vmovq"
    if is_vec(a) and is_gpr(b):
        return build_vex(c, {map: 1, pp: 1, opc: 0x6e, w: 1 if wide else 0, regf: a.reg.num, rm: b})
    if is_gpr(a) and is_vec(b):
        return build_vex(c, {map: 1, pp: 1, opc: 0x7e, w: 1 if wide else 0, regf: b.reg.num, rm: a})
    if is_vec(a) and is_vec(b) and wide:
        return build_vex(c, {map: 1, pp: 2, opc: 0x7e, regf: a.reg.num, rm: b})
    if is_vec(a) and b.k == "mem":
        return build_vex(c, {map: 1, pp: 2 if wide else 1, opc: 0x7e if wide else 0x6e, regf: a.reg.num, rm: b})
    if a.k == "mem" and is_vec(b):
        return build_vex(c, {map: 1, pp: 1, opc: 0xd6 if wide else 0x7e, regf: b.reg.num, rm: a})
    fail("invalid operands for " .. mn, c.line)

# BMI1 / BMI2: GPR forms
func h_bmi(c, mn, o, pp, map, opc, form):
    let sz = 0
    for q in o:
        if is_gpr(q):
            sz = q.reg.bits
            break
    if sz != 32 and sz != 64:
        fail("invalid operands for " .. mn, c.line)
    let w = 1 if sz == 64 else 0
    if form == "rvm":
        need_ops(c, mn, o, 3)
        return build_vex(c, {map: map, pp: pp, opc: opc, w: w, regf: o[0].reg.num, vvvv: o[1].reg.num, rm: o[2]})
    if form == "rmv":
        need_ops(c, mn, o, 3)
        return build_vex(c, {map: map, pp: pp, opc: opc, w: w, regf: o[0].reg.num, rm: o[1], vvvv: o[2].reg.num})
    if form == "rmi":
        need_ops(c, mn, o, 3)
        return build_vex(c, {map: map, pp: pp, opc: opc, w: w, regf: o[0].reg.num, rm: o[1], imm: le(o[2].v, 1)})
    # vm: blsr / blsmsk / blsi (opcode extension in `form`)
    need_ops(c, mn, o, 2)
    return build_vex(c, {map: map, pp: pp, opc: opc, w: w, regf: form, vvvv: o[0].reg.num, rm: o[1]})

func setup_vex_mnem():
    for nm in SSE:
        let base = nm
        if NO_VEX.contains(base):
            continue
        if base == "movd" or base == "movq":
            continue
        MNEM["v" .. base] = (c, o) => h_vex_sse(c, base, o)
    MNEM["vmovd"] = (c, o) => h_vmov_dq(c, "vmovd", o)
    MNEM["vmovq"] = (c, o) => h_vmov_dq(c, "vmovq", o)
    for nm in VEXT:
        MNEM[nm] = (c, o) => h_vex_x(c, nm, o)
    MNEM["vzeroupper"] = (c, o) => [0xc5, 0xf8, 0x77]
    MNEM["vzeroall"] = (c, o) => [0xc5, 0xfc, 0x77]
    MNEM["vmovntps"] = (c, o) => build_vex(c, {map: 1, pp: 0, opc: 0x2b, regf: o[1].reg.num, rm: o[0], l: vl(o)})
    MNEM["vmovntpd"] = (c, o) => build_vex(c, {map: 1, pp: 1, opc: 0x2b, regf: o[1].reg.num, rm: o[0], l: vl(o)})
    MNEM["vmovntdq"] = (c, o) => build_vex(c, {map: 1, pp: 1, opc: 0xe7, regf: o[1].reg.num, rm: o[0], l: vl(o)})
    MNEM["vldmxcsr"] = (c, o) => build_vex(c, {map: 1, pp: 0, opc: 0xae, regf: 2, rm: o[0]})
    MNEM["vstmxcsr"] = (c, o) => build_vex(c, {map: 1, pp: 0, opc: 0xae, regf: 3, rm: o[0]})
    let ords = {"132": 0x90, "213": 0xa0, "231": 0xb0}
    let ops = {madd: 8, msub: 10, nmadd: 12, nmsub: 14}
    for fo in ops:
        for ord in ords:
            for sfx in ["ps", "pd", "ss", "sd"]:
                let scalar = sfx == "ss" or sfx == "sd"
                MNEM["vf" .. fo .. ord .. sfx] = (c, o) => h_fma(c, "vf" .. fo .. ord .. sfx, o, ords[ord] + ops[fo] + (1 if scalar else 0), 1 if sfx == "pd" or sfx == "sd" else 0, scalar)
    for ord in ords:
        for sfx in ["ps", "pd"]:
            MNEM["vfmaddsub" .. ord .. sfx] = (c, o) => h_fma(c, "vfmaddsub" .. ord .. sfx, o, ords[ord] + 6, 1 if sfx == "pd" else 0, false)
            MNEM["vfmsubadd" .. ord .. sfx] = (c, o) => h_fma(c, "vfmsubadd" .. ord .. sfx, o, ords[ord] + 7, 1 if sfx == "pd" else 0, false)
    MNEM["andn"] = (c, o) => h_bmi(c, "andn", o, 0, 2, 0xf2, "rvm")
    MNEM["bextr"] = (c, o) => h_bmi(c, "bextr", o, 0, 2, 0xf7, "rmv")
    MNEM["bzhi"] = (c, o) => h_bmi(c, "bzhi", o, 0, 2, 0xf5, "rmv")
    MNEM["pdep"] = (c, o) => h_bmi(c, "pdep", o, 3, 2, 0xf5, "rvm")
    MNEM["pext"] = (c, o) => h_bmi(c, "pext", o, 2, 2, 0xf5, "rvm")
    MNEM["mulx"] = (c, o) => h_bmi(c, "mulx", o, 3, 2, 0xf6, "rvm")
    MNEM["sarx"] = (c, o) => h_bmi(c, "sarx", o, 2, 2, 0xf7, "rmv")
    MNEM["shlx"] = (c, o) => h_bmi(c, "shlx", o, 1, 2, 0xf7, "rmv")
    MNEM["shrx"] = (c, o) => h_bmi(c, "shrx", o, 3, 2, 0xf7, "rmv")
    MNEM["rorx"] = (c, o) => h_bmi(c, "rorx", o, 3, 3, 0xf0, "rmi")
    MNEM["blsr"] = (c, o) => h_bmi(c, "blsr", o, 0, 2, 0xf3, 1)
    MNEM["blsmsk"] = (c, o) => h_bmi(c, "blsmsk", o, 0, 2, 0xf3, 2)
    MNEM["blsi"] = (c, o) => h_bmi(c, "blsi", o, 0, 2, 0xf3, 3)
setup_vex_mnem()

# ---- x87 floating point -------------------------------------------------------------------------------
const X87_NOARG = {fld1: [0xd9, 0xe8], fldl2t: [0xd9, 0xe9], fldl2e: [0xd9, 0xea], fldpi: [0xd9, 0xeb], fldlg2: [0xd9, 0xec], fldln2: [0xd9, 0xed], fldz: [0xd9, 0xee],
                   fchs: [0xd9, 0xe0], fabs: [0xd9, 0xe1], ftst: [0xd9, 0xe4], fxam: [0xd9, 0xe5], f2xm1: [0xd9, 0xf0], fyl2x: [0xd9, 0xf1], fptan: [0xd9, 0xf2],
                   fpatan: [0xd9, 0xf3], fxtract: [0xd9, 0xf4], fprem1: [0xd9, 0xf5], fdecstp: [0xd9, 0xf6], fincstp: [0xd9, 0xf7], fprem: [0xd9, 0xf8], fyl2xp1: [0xd9, 0xf9],
                   fsqrt: [0xd9, 0xfa], fsincos: [0xd9, 0xfb], frndint: [0xd9, 0xfc], fscale: [0xd9, 0xfd], fsin: [0xd9, 0xfe], fcos: [0xd9, 0xff], fnop: [0xd9, 0xd0],
                   fcompp: [0xde, 0xd9], fucompp: [0xda, 0xe9], fninit: [0xdb, 0xe3], finit: [0x9b, 0xdb, 0xe3], fnclex: [0xdb, 0xe2], fclex: [0x9b, 0xdb, 0xe2],
                   feni: [0xdb, 0xe0], fdisi: [0xdb, 0xe1], fsetpm: [0xdb, 0xe4], fnstsw_ax: [0xdf, 0xe0]}
# arithmetic: name -> [index in the d8 group, register form selector]
const X87_ARITH = {fadd: 0, fmul: 1, fcom: 2, fcomp: 3, fsub: 4, fsubr: 5, fdiv: 6, fdivr: 7}
const X87_INT = {fiadd: 0, fimul: 1, ficom: 2, ficomp: 3, fisub: 4, fisubr: 5, fidiv: 6, fidivr: 7}
# loads / stores of memory operands: name -> {size: [opcode, ext]}
const X87_MEM = {fld: {32: [0xd9, 0], 64: [0xdd, 0], 80: [0xdb, 5]}, fst: {32: [0xd9, 2], 64: [0xdd, 2]}, fstp: {32: [0xd9, 3], 64: [0xdd, 3], 80: [0xdb, 7]},
                 fild: {16: [0xdf, 0], 32: [0xdb, 0], 64: [0xdf, 5]}, fist: {16: [0xdf, 2], 32: [0xdb, 2]}, fistp: {16: [0xdf, 3], 32: [0xdb, 3], 64: [0xdf, 7]},
                 fisttp: {16: [0xdf, 1], 32: [0xdb, 1], 64: [0xdd, 1]}}
const X87_CTL = {fldcw: [0xd9, 5, false], fnstcw: [0xd9, 7, false], fstcw: [0xd9, 7, true], fnstsw: [0xdd, 7, false], fstsw: [0xdd, 7, true],
                 fldenv: [0xd9, 4, false], fnstenv: [0xd9, 6, false], fstenv: [0xd9, 6, true], frstor: [0xdd, 4, false], fnsave: [0xdd, 6, false], fsave: [0xdd, 6, true],
                 fbld: [0xdf, 4, false], fbstp: [0xdf, 6, false]}
# register forms: name -> [opcode, base] for `name st(i)` / `name st0, st(i)`
const X87_CMOV = {fcmovb: [0xda, 0xc0], fcmove: [0xda, 0xc8], fcmovbe: [0xda, 0xd0], fcmovu: [0xda, 0xd8], fcmovnb: [0xdb, 0xc0], fcmovne: [0xdb, 0xc8], fcmovnbe: [0xdb, 0xd0], fcmovnu: [0xdb, 0xd8],
                  fcomi: [0xdb, 0xf0], fucomi: [0xdb, 0xe8], fcomip: [0xdf, 0xf0], fucomip: [0xdf, 0xe8]}
const X87_ONE = {fxch: [0xd9, 0xc8], fucom: [0xdd, 0xe0], fucomp: [0xdd, 0xe8], ffree: [0xdd, 0xc0]}

func is_st(o):
    return o.k == "reg" and o.reg.cls == "st"

func x87_mem(c, opc, ext, m, wait):
    let b = build(c, {opc: [opc], regf: ext, rm: m, opsz: 0})
    return cat([0x9b], b) if wait else b

func h_x87_mem(c, mn, o):
    need_ops(c, mn, o, 1)
    let tab = X87_MEM[mn]
    if is_st(o[0]):
        if mn == "fld":
            return [0xd9, 0xc0 + o[0].reg.num]
        if mn == "fst":
            return [0xdd, 0xd0 + o[0].reg.num]
        if mn == "fstp":
            return [0xdd, 0xd8 + o[0].reg.num]
        fail("invalid operands for " .. mn, c.line)
    if o[0].k != "mem" or not has(tab, o[0].size):
        fail("invalid operand size for " .. mn, c.line)
    let e = tab[o[0].size]
    return x87_mem(c, e[0], e[1], o[0], false)

func h_x87_arith(c, mn, o, pop):
    let name = mn.slice(0, len(mn) - 1) if pop else mn
    let n = X87_ARITH[name]
    let base_d8 = 0xc0 + n * 8
    if not pop and len(o) == 1 and o[0].k == "mem":
        if o[0].size == 32:
            return x87_mem(c, 0xd8, n, o[0], false)
        if o[0].size == 64:
            return x87_mem(c, 0xdc, n, o[0], false)
        fail("operation size not specified", c.line)
    # Intel's reversed encodings of fsub/fsubr/fdiv/fdivr when the destination is st(i)
    let rev = n
    if n == 4 or n == 5 or n == 6 or n == 7:
        rev = n ^ 1
    let base_dc = 0xc0 + rev * 8
    if name == "fcom" or name == "fcomp":
        if pop:
            fail("invalid instruction " .. mn, c.line)
        need_ops(c, mn, o, 0, 2)
        let i = o[len(o) - 1].reg.num if len(o) >= 1 else 1
        return [0xd8, base_d8 + i]
    if len(o) == 0:
        return [0xde, base_dc + 1] if pop else fail("invalid operands for " .. mn, c.line)
    if len(o) == 1:
        if not is_st(o[0]):
            fail("invalid operands for " .. mn, c.line)
        return [0xde, base_dc + o[0].reg.num] if pop else [0xd8, base_d8 + o[0].reg.num]
    need_ops(c, mn, o, 2)
    if not (is_st(o[0]) and is_st(o[1])):
        fail("invalid operands for " .. mn, c.line)
    if pop:
        if o[1].reg.num != 0:
            fail("invalid operands for " .. mn, c.line)
        return [0xde, base_dc + o[0].reg.num]
    if o[0].reg.num == 0:
        return [0xd8, base_d8 + o[1].reg.num]
    if o[1].reg.num == 0:
        return [0xdc, base_dc + o[0].reg.num]
    fail("invalid operands for " .. mn, c.line)

func h_x87_int(c, mn, o):
    need_ops(c, mn, o, 1)
    let n = X87_INT[mn]
    if o[0].k != "mem":
        fail("invalid operands for " .. mn, c.line)
    if o[0].size == 16:
        return x87_mem(c, 0xde, n, o[0], false)
    if o[0].size == 32:
        return x87_mem(c, 0xda, n, o[0], false)
    fail("operation size not specified", c.line)

func h_x87_ctl(c, mn, o):
    let e = X87_CTL[mn]
    need_ops(c, mn, o, 1)
    if (mn == "fnstsw" or mn == "fstsw") and o[0].k == "reg" and o[0].reg.name == "ax":
        return [0x9b, 0xdf, 0xe0] if mn == "fstsw" else [0xdf, 0xe0]
    if o[0].k != "mem":
        fail("invalid operands for " .. mn, c.line)
    if mn == "fnstsw" or mn == "fstsw":
        return x87_mem(c, 0xdd, 7, o[0], e[2])
    return x87_mem(c, e[0], e[1], o[0], e[2])

func h_x87_reg(c, mn, o):
    let e = X87_CMOV[mn]
    need_ops(c, mn, o, 1, 2)
    let i = o[len(o) - 1]
    if not is_st(i) or (len(o) == 2 and not (is_st(o[0]) and o[0].reg.num == 0)):
        fail("invalid operands for " .. mn, c.line)
    return [e[0], e[1] + i.reg.num]

func h_x87_one(c, mn, o):
    let e = X87_ONE[mn]
    need_ops(c, mn, o, 0, 1)
    let i = o[0].reg.num if len(o) == 1 else 1
    if len(o) == 1 and not is_st(o[0]):
        fail("invalid operands for " .. mn, c.line)
    return [e[0], e[1] + i]

func h_x87_noarg(c, mn, o):
    need_ops(c, mn, o, 0)
    return X87_NOARG[mn]

func setup_x87():
    for nm in X87_NOARG:
        if nm != "fnstsw_ax":
            MNEM[nm] = (c, o) => h_x87_noarg(c, nm, o)
    for nm in X87_MEM:
        MNEM[nm] = (c, o) => h_x87_mem(c, nm, o)
    for nm in X87_ARITH:
        MNEM[nm] = (c, o) => h_x87_arith(c, nm, o, false)
        if nm != "fcom" and nm != "fcomp":
            MNEM[nm .. "p"] = (c, o) => h_x87_arith(c, nm .. "p", o, true)
    for nm in X87_INT:
        MNEM[nm] = (c, o) => h_x87_int(c, nm, o)
    for nm in X87_CTL:
        MNEM[nm] = (c, o) => h_x87_ctl(c, nm, o)
    for nm in X87_CMOV:
        MNEM[nm] = (c, o) => h_x87_reg(c, nm, o)
    for nm in X87_ONE:
        MNEM[nm] = (c, o) => h_x87_one(c, nm, o)
    # FXSAVE family and other 0f ae / 0f c7 group members
    for nm in ["fxsave", "fxrstor", "ldmxcsr", "stmxcsr", "xsave", "xrstor", "xsaveopt", "clflush"]:
        let ext = {fxsave: 0, fxrstor: 1, ldmxcsr: 2, stmxcsr: 3, xsave: 4, xrstor: 5, xsaveopt: 6, clflush: 7}[nm]
        MNEM[nm] = (c, o) => build(c, {opc: [0x0f, 0xae], regf: ext, rm: o[0], opsz: 0})
    MNEM["fxsave64"] = (c, o) => build(c, {opc: [0x0f, 0xae], regf: 0, rm: o[0], opsz: 64})
    MNEM["fxrstor64"] = (c, o) => build(c, {opc: [0x0f, 0xae], regf: 1, rm: o[0], opsz: 64})
    MNEM["xsave64"] = (c, o) => build(c, {opc: [0x0f, 0xae], regf: 4, rm: o[0], opsz: 64})
    MNEM["xrstor64"] = (c, o) => build(c, {opc: [0x0f, 0xae], regf: 5, rm: o[0], opsz: 64})
setup_x87()

# ---- more system / OS instructions ---------------------------------------------------------------------
const SIMPLE2 = {vmcall: [0x0f, 0x01, 0xc1], vmlaunch: [0x0f, 0x01, 0xc2], vmresume: [0x0f, 0x01, 0xc3], vmxoff: [0x0f, 0x01, 0xc4], vmfunc: [0x0f, 0x01, 0xd4],
                  xend: [0x0f, 0x01, 0xd5], xtest: [0x0f, 0x01, 0xd6], clac: [0x0f, 0x01, 0xca], stac: [0x0f, 0x01, 0xcb], xsetbv: [0x0f, 0x01, 0xd1],
                  rdpkru: [0x0f, 0x01, 0xee], wrpkru: [0x0f, 0x01, 0xef], serialize: [0x0f, 0x01, 0xe8], endbr64: [0xf3, 0x0f, 0x1e, 0xfa], endbr32: [0xf3, 0x0f, 0x1e, 0xfb],
                  vmmcall: [0x0f, 0x01, 0xd9], vmrun: [0x0f, 0x01, 0xd8], vmload: [0x0f, 0x01, 0xda], vmsave: [0x0f, 0x01, 0xdb], stgi: [0x0f, 0x01, 0xdc], clgi: [0x0f, 0x01, 0xdd],
                  skinit: [0x0f, 0x01, 0xde], invlpga: [0x0f, 0x01, 0xdf], clzero: [0x0f, 0x01, 0xfc], wbnoinvd: [0xf3, 0x0f, 0x09], aaa: [0x37], aas: [0x3f], daa: [0x27], das: [0x2f],
                  salc: [0xd6], getsec: [0x0f, 0x37], ud2a: [0x0f, 0x0b], lret: [0xcb]}
# name: [prefix (0 none), opcode, extension, form]; forms: m = memory only, r = register only (r/m size from the register)
const GRP_MEM = {prefetchnta: [0, [0x0f, 0x18], 0], prefetcht0: [0, [0x0f, 0x18], 1], prefetcht1: [0, [0x0f, 0x18], 2], prefetcht2: [0, [0x0f, 0x18], 3],
                 prefetch: [0, [0x0f, 0x0d], 0], prefetchw: [0, [0x0f, 0x0d], 1], prefetchwt1: [0, [0x0f, 0x0d], 2],
                 clflushopt: [0x66, [0x0f, 0xae], 7], clwb: [0x66, [0x0f, 0xae], 6], cldemote: [0, [0x0f, 0x1c], 0],
                 vmxon: [0xf3, [0x0f, 0xc7], 6], vmclear: [0x66, [0x0f, 0xc7], 6], vmptrld: [0, [0x0f, 0xc7], 6], vmptrst: [0, [0x0f, 0xc7], 7],
                 xsavec: [0, [0x0f, 0xc7], 4], xsaves: [0, [0x0f, 0xc7], 5], xrstors: [0, [0x0f, 0xc7], 3]}
const GRP_REG = {rdrand: [0, [0x0f, 0xc7], 6], rdseed: [0, [0x0f, 0xc7], 7], rdpid: [0xf3, [0x0f, 0xc7], 7],
                 rdfsbase: [0xf3, [0x0f, 0xae], 0], rdgsbase: [0xf3, [0x0f, 0xae], 1], wrfsbase: [0xf3, [0x0f, 0xae], 2], wrgsbase: [0xf3, [0x0f, 0xae], 3]}
# r, r/m of the same size
const RRM = {lar: [0, [0x0f, 0x02]], lsl: [0, [0x0f, 0x03]], adcx: [0x66, [0x0f, 0x38, 0xf6]], adox: [0xf3, [0x0f, 0x38, 0xf6]], bound: [0, [0x62]],
             lfs: [0, [0x0f, 0xb4]], lgs: [0, [0x0f, 0xb5]], lss: [0, [0x0f, 0xb2]], ud0: [0, [0x0f, 0xff]], ud1: [0, [0x0f, 0xb9]],
             invpcid: [0x66, [0x0f, 0x38, 0x82]], vmwrite: [0, [0x0f, 0x79]]}

func h_grp_mem(c, mn, o):
    need_ops(c, mn, o, 1)
    let e = GRP_MEM[mn]
    if o[0].k != "mem":
        fail("memory operand expected for " .. mn, c.line)
    return build(c, {opc: e[1], regf: e[2], rm: o[0], opsz: 0, extra: e[0] if e[0] != 0 else nil})

func h_grp_reg(c, mn, o):
    need_ops(c, mn, o, 1)
    let e = GRP_REG[mn]
    if not is_gpr(o[0]) or o[0].reg.bits < 16:
        fail("invalid operands for " .. mn, c.line)
    let sz = o[0].reg.bits
    if mn == "rdpid":
        sz = 0
    return build(c, {opc: e[1], regf: e[2], rm: o[0], opsz: sz, extra: e[0] if e[0] != 0 else nil})

func h_rrm(c, mn, o):
    need_ops(c, mn, o, 2)
    let e = RRM[mn]
    if not is_gpr(o[0]):
        fail("invalid operands for " .. mn, c.line)
    if mn == "vmwrite":
        return build(c, {opc: e[1], regf: o[0].reg.num, rm: o[1], opsz: 0})
    if mn == "invpcid":
        return build(c, {opc: e[1], regf: o[0].reg.num, rm: o[1], opsz: 64 if o[0].reg.bits == 64 else 0, extra: 0x66})
    return build(c, {opc: e[1], regf: o[0].reg.num, rm: o[1], opsz: o[0].reg.bits, extra: e[0] if e[0] != 0 else nil})

func h_crc32(c, mn, o):
    need_ops(c, mn, o, 2)
    if not is_gpr(o[0]) or (o[0].reg.bits != 32 and o[0].reg.bits != 64):
        fail("invalid operands for crc32", c.line)
    let sz = o[1].reg.bits if o[1].k == "reg" else o[1].size
    if sz != 8 and sz != 16 and sz != 32 and sz != 64:
        fail("operation size not specified", c.line)
    let opsz = o[0].reg.bits
    if sz == 16:
        return build(c, {opc: [0x0f, 0x38, 0xf1], regf: o[0].reg.num, rm: o[1], opsz: 16, extra: 0xf2, p66: true, norexw: true})
    return build(c, {opc: [0x0f, 0x38, 0xf0 if sz == 8 else 0xf1], regf: o[0].reg.num, rm: o[1], opsz: opsz, extra: 0xf2, bregs: bregs_of(o)})

func h_movbe(c, mn, o):
    need_ops(c, mn, o, 2)
    if is_gpr(o[0]) and o[1].k == "mem":
        return build(c, {opc: [0x0f, 0x38, 0xf0], regf: o[0].reg.num, rm: o[1], opsz: o[0].reg.bits})
    if o[0].k == "mem" and is_gpr(o[1]):
        return build(c, {opc: [0x0f, 0x38, 0xf1], regf: o[1].reg.num, rm: o[0], opsz: o[1].reg.bits})
    fail("invalid operands for movbe", c.line)

func h_movnti(c, mn, o):
    need_ops(c, mn, o, 2)
    if o[0].k != "mem" or not is_gpr(o[1]) or o[1].reg.bits < 32:
        fail("invalid operands for movnti", c.line)
    return build(c, {opc: [0x0f, 0xc3], regf: o[1].reg.num, rm: o[0], opsz: o[1].reg.bits})

func h_vmread(c, mn, o):
    need_ops(c, mn, o, 2)
    if not is_gpr(o[1]):
        fail("invalid operands for vmread", c.line)
    return build(c, {opc: [0x0f, 0x78], regf: o[1].reg.num, rm: o[0], opsz: 0})

func h_arpl(c, mn, o):
    need_ops(c, mn, o, 2)
    if c.bits == 64:
        fail("arpl is not available in 64-bit mode", c.line)
    if not (is_gpr(o[1]) and o[1].reg.bits == 16):
        fail("invalid operands for arpl", c.line)
    return build(c, {opc: [0x63], regf: o[1].reg.num, rm: o[0], opsz: 0, p66: false})

func h_movdir(c, mn, o):
    need_ops(c, mn, o, 2)
    if mn == "movdiri":
        return build(c, {opc: [0x0f, 0x38, 0xf9], regf: o[1].reg.num, rm: o[0], opsz: o[1].reg.bits})
    return build(c, {opc: [0x0f, 0x38, 0xf8], regf: o[0].reg.num, rm: o[1], opsz: 0, extra: 0x66})

func h_ad(c, mn, o):
    need_ops(c, mn, o, 0, 1)
    if c.bits == 64:
        fail("'" .. mn .. "' is not available in 64-bit mode", c.line)
    return [0xd4 if mn == "aam" else 0xd5, o[0].v if len(o) == 1 else 10]

func h_xbegin(c, mn, o):
    need_ops(c, mn, o, 1)
    let n = 2 if c.bits == 16 else 4
    let start = c.here
    let rel = o[0].v - (start + 2 + n)
    return cat([0xc7, 0xf8], le(rel, n))

func h_xabort(c, mn, o):
    need_ops(c, mn, o, 1)
    return [0xc6, 0xf8, o[0].v & 255]

func setup_sys():
    for nm in SIMPLE2:
        MNEM[nm] = (c, o) => SIMPLE2[nm]
    for nm in GRP_MEM:
        MNEM[nm] = (c, o) => h_grp_mem(c, nm, o)
    for nm in GRP_REG:
        MNEM[nm] = (c, o) => h_grp_reg(c, nm, o)
    for nm in RRM:
        MNEM[nm] = (c, o) => h_rrm(c, nm, o)
    MNEM["crc32"] = (c, o) => h_crc32(c, "crc32", o)
    MNEM["movbe"] = (c, o) => h_movbe(c, "movbe", o)
    MNEM["movnti"] = (c, o) => h_movnti(c, "movnti", o)
    MNEM["vmread"] = (c, o) => h_vmread(c, "vmread", o)
    MNEM["arpl"] = (c, o) => h_arpl(c, "arpl", o)
    MNEM["movdiri"] = (c, o) => h_movdir(c, "movdiri", o)
    MNEM["movdir64b"] = (c, o) => h_movdir(c, "movdir64b", o)
    MNEM["aam"] = (c, o) => h_ad(c, "aam", o)
    MNEM["aad"] = (c, o) => h_ad(c, "aad", o)
    MNEM["xbegin"] = (c, o) => h_xbegin(c, "xbegin", o)
    MNEM["xabort"] = (c, o) => h_xabort(c, "xabort", o)
setup_sys()

# ---- AVX-512 (EVEX) -----------------------------------------------------------------------------------
# "name prefix map opcode W form tuple [store-opcode]": W 0|1; forms: rvm rm rvmi rmi mr vmi (vvvv=dest, imm) rvm_k rvmi_k (destination is a mask register) gpr (rm is a
# general register); tuples (the disp8*N unit): fv (full vector, or the element with {1toN}) fvm (full vector) t1s (one element) hvm (half) qvm (quarter) ovm (eighth) m128
# t4 (16 bytes) t8 (32 bytes) n8 (8 bytes)
const EVEX_TABLE = [
    "vmovaps - 1 28 0 rm fvm 29", "vmovapd 66 1 28 1 rm fvm 29", "vmovups - 1 10 0 rm fvm 11", "vmovupd 66 1 10 1 rm fvm 11",
    "vmovdqa32 66 1 6f 0 rm fvm 7f", "vmovdqa64 66 1 6f 1 rm fvm 7f", "vmovdqu32 f3 1 6f 0 rm fvm 7f", "vmovdqu64 f3 1 6f 1 rm fvm 7f",
    "vmovdqu8 f2 1 6f 0 rm fvm 7f", "vmovdqu16 f2 1 6f 1 rm fvm 7f",
    "vmovntdq 66 1 e7 0 mr fvm", "vmovntps - 1 2b 0 mr fvm", "vmovntpd 66 1 2b 1 mr fvm", "vmovntdqa 66 2 2a 0 rm fvm",
    "vaddps - 1 58 0 rvm fv", "vaddpd 66 1 58 1 rvm fv", "vaddss f3 1 58 0 rvm t1s", "vaddsd f2 1 58 1 rvm t1s",
    "vmulps - 1 59 0 rvm fv", "vmulpd 66 1 59 1 rvm fv", "vmulss f3 1 59 0 rvm t1s", "vmulsd f2 1 59 1 rvm t1s",
    "vsubps - 1 5c 0 rvm fv", "vsubpd 66 1 5c 1 rvm fv", "vsubss f3 1 5c 0 rvm t1s", "vsubsd f2 1 5c 1 rvm t1s",
    "vdivps - 1 5e 0 rvm fv", "vdivpd 66 1 5e 1 rvm fv", "vdivss f3 1 5e 0 rvm t1s", "vdivsd f2 1 5e 1 rvm t1s",
    "vminps - 1 5d 0 rvm fv", "vminpd 66 1 5d 1 rvm fv", "vminss f3 1 5d 0 rvm t1s", "vminsd f2 1 5d 1 rvm t1s",
    "vmaxps - 1 5f 0 rvm fv", "vmaxpd 66 1 5f 1 rvm fv", "vmaxss f3 1 5f 0 rvm t1s", "vmaxsd f2 1 5f 1 rvm t1s",
    "vsqrtps - 1 51 0 rm fv", "vsqrtpd 66 1 51 1 rm fv", "vsqrtss f3 1 51 0 rvm t1s", "vsqrtsd f2 1 51 1 rvm t1s",
    "vandps - 1 54 0 rvm fv", "vandpd 66 1 54 1 rvm fv", "vandnps - 1 55 0 rvm fv", "vandnpd 66 1 55 1 rvm fv",
    "vorps - 1 56 0 rvm fv", "vorpd 66 1 56 1 rvm fv", "vxorps - 1 57 0 rvm fv", "vxorpd 66 1 57 1 rvm fv",
    "vunpcklps - 1 14 0 rvm fv", "vunpcklpd 66 1 14 1 rvm fv", "vunpckhps - 1 15 0 rvm fv", "vunpckhpd 66 1 15 1 rvm fv",
    "vshufps - 1 c6 0 rvmi fv", "vshufpd 66 1 c6 1 rvmi fv",
    "vpaddb 66 1 fc 0 rvm fvm", "vpaddw 66 1 fd 0 rvm fvm", "vpaddd 66 1 fe 0 rvm fv", "vpaddq 66 1 d4 1 rvm fv",
    "vpsubb 66 1 f8 0 rvm fvm", "vpsubw 66 1 f9 0 rvm fvm", "vpsubd 66 1 fa 0 rvm fv", "vpsubq 66 1 fb 1 rvm fv",
    "vpaddsb 66 1 ec 0 rvm fvm", "vpaddsw 66 1 ed 0 rvm fvm", "vpaddusb 66 1 dc 0 rvm fvm", "vpaddusw 66 1 dd 0 rvm fvm",
    "vpsubsb 66 1 e8 0 rvm fvm", "vpsubsw 66 1 e9 0 rvm fvm", "vpsubusb 66 1 d8 0 rvm fvm", "vpsubusw 66 1 d9 0 rvm fvm",
    "vpandd 66 1 db 0 rvm fv", "vpandq 66 1 db 1 rvm fv", "vpandnd 66 1 df 0 rvm fv", "vpandnq 66 1 df 1 rvm fv",
    "vpord 66 1 eb 0 rvm fv", "vporq 66 1 eb 1 rvm fv", "vpxord 66 1 ef 0 rvm fv", "vpxorq 66 1 ef 1 rvm fv",
    "vpmulld 66 2 40 0 rvm fv", "vpmullq 66 2 40 1 rvm fv", "vpmuludq 66 1 f4 1 rvm fv", "vpmuldq 66 2 28 1 rvm fv", "vpmullw 66 1 d5 0 rvm fvm",
    "vpmulhw 66 1 e5 0 rvm fvm", "vpmulhuw 66 1 e4 0 rvm fvm", "vpmaddwd 66 1 f5 0 rvm fvm", "vpmaddubsw 66 2 04 0 rvm fvm",
    "vpavgb 66 1 e0 0 rvm fvm", "vpavgw 66 1 e3 0 rvm fvm", "vpsadbw 66 1 f6 0 rvm fvm",
    "vpminsb 66 2 38 0 rvm fvm", "vpminsw 66 1 ea 0 rvm fvm", "vpminsd 66 2 39 0 rvm fv", "vpminsq 66 2 39 1 rvm fv",
    "vpminub 66 1 da 0 rvm fvm", "vpminuw 66 2 3a 0 rvm fvm", "vpminud 66 2 3b 0 rvm fv", "vpminuq 66 2 3b 1 rvm fv",
    "vpmaxsb 66 2 3c 0 rvm fvm", "vpmaxsw 66 1 ee 0 rvm fvm", "vpmaxsd 66 2 3d 0 rvm fv", "vpmaxsq 66 2 3d 1 rvm fv",
    "vpmaxub 66 1 de 0 rvm fvm", "vpmaxuw 66 2 3e 0 rvm fvm", "vpmaxud 66 2 3f 0 rvm fv", "vpmaxuq 66 2 3f 1 rvm fv",
    "vpabsb 66 2 1c 0 rm fvm", "vpabsw 66 2 1d 0 rm fvm", "vpabsd 66 2 1e 0 rm fv", "vpabsq 66 2 1f 1 rm fv",
    "vpshufb 66 2 00 0 rvm fvm", "vpshufd 66 1 70 0 rmi fv", "vpshufhw f3 1 70 0 rmi fvm", "vpshuflw f2 1 70 0 rmi fvm",
    "vpunpcklbw 66 1 60 0 rvm fvm", "vpunpcklwd 66 1 61 0 rvm fvm", "vpunpckldq 66 1 62 0 rvm fv", "vpunpcklqdq 66 1 6c 1 rvm fv",
    "vpunpckhbw 66 1 68 0 rvm fvm", "vpunpckhwd 66 1 69 0 rvm fvm", "vpunpckhdq 66 1 6a 0 rvm fv", "vpunpckhqdq 66 1 6d 1 rvm fv",
    "vpacksswb 66 1 63 0 rvm fvm", "vpackuswb 66 1 67 0 rvm fvm", "vpackssdw 66 1 6b 0 rvm fv", "vpackusdw 66 2 2b 0 rvm fv",
    "vpermd 66 2 36 0 rvm fv", "vpermq 66 2 36 1 rvm fv", "vpermps 66 2 16 0 rvm fv", "vpermpd 66 2 16 1 rvm fv", "vpermb 66 2 8d 0 rvm fvm", "vpermw 66 2 8d 1 rvm fvm",
    "vpermt2d 66 2 7e 0 rvm fv", "vpermt2q 66 2 7e 1 rvm fv", "vpermt2ps 66 2 7f 0 rvm fv", "vpermt2pd 66 2 7f 1 rvm fv",
    "vpermi2d 66 2 76 0 rvm fv", "vpermi2q 66 2 76 1 rvm fv", "vpermi2ps 66 2 77 0 rvm fv", "vpermi2pd 66 2 77 1 rvm fv",
    "vpermilps 66 2 0c 0 rvm fv", "vpermilpd 66 2 0d 1 rvm fv",
    "vpsllw 66 1 f1 0 rvm m128", "vpslld 66 1 f2 0 rvm m128", "vpsllq 66 1 f3 1 rvm m128", "vpsrlw 66 1 d1 0 rvm m128", "vpsrld 66 1 d2 0 rvm m128", "vpsrlq 66 1 d3 1 rvm m128",
    "vpsraw 66 1 e1 0 rvm m128", "vpsrad 66 1 e2 0 rvm m128", "vpsraq 66 1 e2 1 rvm m128",
    "vpsllvd 66 2 47 0 rvm fv", "vpsllvq 66 2 47 1 rvm fv", "vpsrlvd 66 2 45 0 rvm fv", "vpsrlvq 66 2 45 1 rvm fv", "vpsravd 66 2 46 0 rvm fv", "vpsravq 66 2 46 1 rvm fv",
    "vprolvd 66 2 15 0 rvm fv", "vprolvq 66 2 15 1 rvm fv", "vprorvd 66 2 14 0 rvm fv", "vprorvq 66 2 14 1 rvm fv",
    "vpternlogd 66 3 25 0 rvmi fv", "vpternlogq 66 3 25 1 rvmi fv", "valignd 66 3 03 0 rvmi fv", "valignq 66 3 03 1 rvmi fv",
    "vshuff32x4 66 3 23 0 rvmi fv", "vshuff64x2 66 3 23 1 rvmi fv", "vshufi32x4 66 3 43 0 rvmi fv", "vshufi64x2 66 3 43 1 rvmi fv",
    "vpalignr 66 3 0f 0 rvmi fvm", "vpermq_i 66 3 00 1 rmi fv", "vpermpd_i 66 3 01 1 rmi fv", "vpermilps_i 66 3 04 0 rmi fv", "vpermilpd_i 66 3 05 1 rmi fv",
    "vrndscaleps 66 3 08 0 rmi fv", "vrndscalepd 66 3 09 1 rmi fv", "vrndscaless 66 3 0a 0 rvmi t1s", "vrndscalesd 66 3 0b 1 rvmi t1s",
    "vreduceps 66 3 56 0 rmi fv", "vreducepd 66 3 56 1 rmi fv", "vrangeps 66 3 50 0 rvmi fv", "vrangepd 66 3 50 1 rvmi fv",
    "vfixupimmps 66 3 54 0 rvmi fv", "vfixupimmpd 66 3 54 1 rvmi fv",
    "vrcp14ps 66 2 4c 0 rm fv", "vrcp14pd 66 2 4c 1 rm fv", "vrcp14ss 66 2 4d 0 rvm t1s", "vrcp14sd 66 2 4d 1 rvm t1s",
    "vrsqrt14ps 66 2 4e 0 rm fv", "vrsqrt14pd 66 2 4e 1 rm fv", "vrsqrt14ss 66 2 4f 0 rvm t1s", "vrsqrt14sd 66 2 4f 1 rvm t1s",
    "vgetexpps 66 2 42 0 rm fv", "vgetexppd 66 2 42 1 rm fv", "vscalefps 66 2 2c 0 rvm fv", "vscalefpd 66 2 2c 1 rvm fv",
    "vplzcntd 66 2 44 0 rm fv", "vplzcntq 66 2 44 1 rm fv", "vpconflictd 66 2 c4 0 rm fv", "vpconflictq 66 2 c4 1 rm fv",
    "vpopcntd 66 2 55 0 rm fv", "vpopcntq 66 2 55 1 rm fv", "vpopcntb 66 2 54 0 rm fvm", "vpopcntw 66 2 54 1 rm fvm",
    "vpdpbusd 66 2 50 0 rvm fv", "vpdpwssd 66 2 52 0 rvm fv", "vpmultishiftqb 66 2 83 1 rvm fv",
    "vcvtdq2ps - 1 5b 0 rm fv", "vcvtps2dq 66 1 5b 0 rm fv", "vcvttps2dq f3 1 5b 0 rm fv", "vcvtudq2ps f2 1 7a 0 rm fv", "vcvtps2udq - 1 79 0 rm fv", "vcvttps2udq - 1 78 0 rm fv",
    "vcvtqq2pd f3 1 e6 1 rm fv", "vcvtuqq2pd f3 1 7a 1 rm fv", "vcvtpd2qq 66 1 7b 1 rm fv", "vcvttpd2qq 66 1 7a 1 rm fv", "vcvtpd2uqq 66 1 79 1 rm fv", "vcvttpd2uqq 66 1 78 1 rm fv",
    "vcvtps2pd - 1 5a 0 rm hvm", "vcvtdq2pd f3 1 e6 0 rm hvm", "vcvtudq2pd f3 1 7a 0 rm hvm",
    "vpmovzxbw 66 2 30 0 rm hvm", "vpmovzxbd 66 2 31 0 rm qvm", "vpmovzxbq 66 2 32 0 rm ovm", "vpmovzxwd 66 2 33 0 rm hvm", "vpmovzxwq 66 2 34 0 rm qvm", "vpmovzxdq 66 2 35 0 rm hvm",
    "vpmovsxbw 66 2 20 0 rm hvm", "vpmovsxbd 66 2 21 0 rm qvm", "vpmovsxbq 66 2 22 0 rm ovm", "vpmovsxwd 66 2 23 0 rm hvm", "vpmovsxwq 66 2 24 0 rm qvm", "vpmovsxdq 66 2 25 0 rm hvm",
    "vbroadcastss 66 2 18 0 rm t1s", "vbroadcastsd 66 2 19 1 rm t1s", "vpbroadcastd 66 2 58 0 rm t1s", "vpbroadcastq 66 2 59 1 rm t1s", "vpbroadcastb 66 2 78 0 rm t1b", "vpbroadcastw 66 2 79 0 rm t1w",
    "vbroadcastf32x4 66 2 1a 0 rm t4", "vbroadcastf64x4 66 2 1b 1 rm t8", "vbroadcasti32x4 66 2 5a 0 rm t4", "vbroadcasti64x4 66 2 5b 1 rm t8",
    "vbroadcastf32x2 66 2 19 0 rm n8", "vbroadcasti32x2 66 2 59 0 rm n8", "vbroadcastf64x2 66 2 1a 1 rm t4", "vbroadcasti64x2 66 2 5a 1 rm t4", "vbroadcastf32x8 66 2 1b 0 rm t8", "vbroadcasti32x8 66 2 5b 0 rm t8",
    "vpbroadcastd_g 66 2 7c 0 gpr t1s", "vpbroadcastq_g 66 2 7c 1 gpr t1s", "vpbroadcastb_g 66 2 7a 0 gpr t1b", "vpbroadcastw_g 66 2 7b 0 gpr t1w",
    "vinsertf32x4 66 3 18 0 rvmi t4", "vinsertf64x2 66 3 18 1 rvmi t4", "vinsertf32x8 66 3 1a 0 rvmi t8", "vinsertf64x4 66 3 1a 1 rvmi t8",
    "vinserti32x4 66 3 38 0 rvmi t4", "vinserti64x2 66 3 38 1 rvmi t4", "vinserti32x8 66 3 3a 0 rvmi t8", "vinserti64x4 66 3 3a 1 rvmi t8",
    "vextractf32x4 66 3 19 0 mri t4", "vextractf64x2 66 3 19 1 mri t4", "vextractf32x8 66 3 1b 0 mri t8", "vextractf64x4 66 3 1b 1 mri t8",
    "vextracti32x4 66 3 39 0 mri t4", "vextracti64x2 66 3 39 1 mri t4", "vextracti32x8 66 3 3b 0 mri t8", "vextracti64x4 66 3 3b 1 mri t8",
    "vcompressps 66 2 8a 0 mr t1s", "vcompresspd 66 2 8a 1 mr t1s", "vpcompressd 66 2 8b 0 mr t1s", "vpcompressq 66 2 8b 1 mr t1s",
    "vexpandps 66 2 88 0 rm t1s", "vexpandpd 66 2 88 1 rm t1s", "vpexpandd 66 2 89 0 rm t1s", "vpexpandq 66 2 89 1 rm t1s",
    "vpcmpeqb 66 1 74 0 rvm_k fvm", "vpcmpeqw 66 1 75 0 rvm_k fvm", "vpcmpeqd 66 1 76 0 rvm_k fv", "vpcmpeqq 66 2 29 1 rvm_k fv",
    "vpcmpgtb 66 1 64 0 rvm_k fvm", "vpcmpgtw 66 1 65 0 rvm_k fvm", "vpcmpgtd 66 1 66 0 rvm_k fv", "vpcmpgtq 66 2 37 1 rvm_k fv",
    "vpcmpb 66 3 3f 0 rvmi_k fvm", "vpcmpub 66 3 3e 0 rvmi_k fvm", "vpcmpw 66 3 3f 1 rvmi_k fvm", "vpcmpuw 66 3 3e 1 rvmi_k fvm",
    "vpcmpd 66 3 1f 0 rvmi_k fv", "vpcmpud 66 3 1e 0 rvmi_k fv", "vpcmpq 66 3 1f 1 rvmi_k fv", "vpcmpuq 66 3 1e 1 rvmi_k fv",
    "vptestmb 66 2 26 0 rvm_k fvm", "vptestmw 66 2 26 1 rvm_k fvm", "vptestmd 66 2 27 0 rvm_k fv", "vptestmq 66 2 27 1 rvm_k fv",
    "vptestnmb f3 2 26 0 rvm_k fvm", "vptestnmw f3 2 26 1 rvm_k fvm", "vptestnmd f3 2 27 0 rvm_k fv", "vptestnmq f3 2 27 1 rvm_k fv",
    "vcmpps - 1 c2 0 rvmi_k fv", "vcmppd 66 1 c2 1 rvmi_k fv", "vcmpss f3 1 c2 0 rvmi_k t1s", "vcmpsd f2 1 c2 1 rvmi_k t1s",
    "vpsllw_i 66 1 71 0 vmi fvm 6", "vpslld_i 66 1 72 0 vmi fv 6", "vpsllq_i 66 1 73 1 vmi fv 6", "vpsrlw_i 66 1 71 0 vmi fvm 2", "vpsrld_i 66 1 72 0 vmi fv 2", "vpsrlq_i 66 1 73 1 vmi fv 2",
    "vpsraw_i 66 1 71 0 vmi fvm 4", "vpsrad_i 66 1 72 0 vmi fv 4", "vpsraq_i 66 1 72 1 vmi fv 4", "vpsrldq_i 66 1 73 0 vmi fvm 3", "vpslldq_i 66 1 73 0 vmi fvm 7",
    "vprold 66 1 72 0 vmi fv 1", "vprolq 66 1 72 1 vmi fv 1", "vprord 66 1 72 0 vmi fv 0", "vprorq 66 1 72 1 vmi fv 0"]
# down-converts (the narrow destination is ModRM.rm: register or memory; dh/dq/do = half / quarter / eighth of the source vector), BF16 and AVX512-FP16 (maps 5 and 6).
# extra tuples: fvh (full, {1toN} elements are words) hvh / qvh (half / quarter, word broadcast) t1h (one word); forms rm_g (gpr destination, W = its size) rvm_g (gpr / memory source, W = its size)
const EVEX_TABLE2 = [
    "vpmovwb f3 2 30 0 mr dh", "vpmovdb f3 2 31 0 mr dq", "vpmovqb f3 2 32 0 mr do", "vpmovdw f3 2 33 0 mr dh", "vpmovqw f3 2 34 0 mr dq", "vpmovqd f3 2 35 0 mr dh",
    "vpmovswb f3 2 20 0 mr dh", "vpmovsdb f3 2 21 0 mr dq", "vpmovsqb f3 2 22 0 mr do", "vpmovsdw f3 2 23 0 mr dh", "vpmovsqw f3 2 24 0 mr dq", "vpmovsqd f3 2 25 0 mr dh",
    "vpmovuswb f3 2 10 0 mr dh", "vpmovusdb f3 2 11 0 mr dq", "vpmovusqb f3 2 12 0 mr do", "vpmovusdw f3 2 13 0 mr dh", "vpmovusqw f3 2 14 0 mr dq", "vpmovusqd f3 2 15 0 mr dh",
    "vcvtneps2bf16 f3 2 72 0 rm fv", "vcvtne2ps2bf16 f2 2 72 0 rvm fv", "vdpbf16ps f3 2 52 0 rvm fv",
    "vaddph - 5 58 0 rvm fvh", "vsubph - 5 5c 0 rvm fvh", "vmulph - 5 59 0 rvm fvh", "vdivph - 5 5e 0 rvm fvh", "vminph - 5 5d 0 rvm fvh", "vmaxph - 5 5f 0 rvm fvh", "vsqrtph - 5 51 0 rm fvh",
    "vaddsh f3 5 58 0 rvm t1h", "vsubsh f3 5 5c 0 rvm t1h", "vmulsh f3 5 59 0 rvm t1h", "vdivsh f3 5 5e 0 rvm t1h", "vminsh f3 5 5d 0 rvm t1h", "vmaxsh f3 5 5f 0 rvm t1h", "vsqrtsh f3 5 51 0 rvm t1h",
    "vcmpph - 3 c2 0 rvmi_k fvh", "vcmpsh f3 3 c2 0 rvmi_k t1h", "vcomish - 5 2f 0 rm t1h", "vucomish - 5 2e 0 rm t1h",
    "vfmaddcph f3 6 56 0 rvm fv", "vfcmaddcph f2 6 56 0 rvm fv", "vfmulcph f3 6 d6 0 rvm fv", "vfcmulcph f2 6 d6 0 rvm fv",
    "vfmaddcsh f3 6 57 0 rvm t1s", "vfcmaddcsh f2 6 57 0 rvm t1s", "vfmulcsh f3 6 d7 0 rvm t1s", "vfcmulcsh f2 6 d7 0 rvm t1s",
    "vgetexpph 66 6 42 0 rm fvh", "vgetexpsh 66 6 43 0 rvm t1h", "vrcpph 66 6 4c 0 rm fvh", "vrcpsh 66 6 4d 0 rvm t1h", "vrsqrtph 66 6 4e 0 rm fvh", "vrsqrtsh 66 6 4f 0 rvm t1h",
    "vscalefph 66 6 2c 0 rvm fvh", "vscalefsh 66 6 2d 0 rvm t1h",
    "vgetmantph - 3 26 0 rmi fvh", "vgetmantsh - 3 27 0 rvmi t1h", "vreduceph - 3 56 0 rmi fvh", "vreducesh - 3 57 0 rvmi t1h",
    "vrndscaleph - 3 08 0 rmi fvh", "vrndscalesh - 3 0a 0 rvmi t1h", "vfpclassph - 3 66 0 rmi fvh", "vfpclasssh - 3 67 0 rmi t1h",
    "vcvtdq2ph - 5 5b 0 rm fv", "vcvtudq2ph f2 5 7a 0 rm fv", "vcvtqq2ph - 5 5b 1 rm fv", "vcvtuqq2ph f2 5 7a 1 rm fv", "vcvtpd2ph 66 5 5a 1 rm fv", "vcvtps2phx 66 5 1d 0 rm fv",
    "vcvtph2dq 66 5 5b 0 rm hvh", "vcvtph2udq - 5 79 0 rm hvh", "vcvttph2dq f3 5 5b 0 rm hvh", "vcvttph2udq - 5 78 0 rm hvh",
    "vcvtph2qq 66 5 7b 0 rm qvh", "vcvtph2uqq 66 5 79 0 rm qvh", "vcvttph2qq 66 5 7a 0 rm qvh", "vcvttph2uqq 66 5 78 0 rm qvh", "vcvtph2pd - 5 5a 0 rm qvh", "vcvtph2psx 66 6 13 0 rm hvh",
    "vcvtw2ph f3 5 7d 0 rm fvh", "vcvtuw2ph f2 5 7d 0 rm fvh", "vcvtph2w 66 5 7d 0 rm fvh", "vcvtph2uw - 5 7d 0 rm fvh", "vcvttph2w 66 5 7c 0 rm fvh", "vcvttph2uw - 5 7c 0 rm fvh",
    "vcvtsh2ss - 6 13 0 rvm t1h", "vcvtss2sh - 5 1d 0 rvm t1s", "vcvtsd2sh f2 5 5a 1 rvm t1s", "vcvtsh2sd f3 5 5a 0 rvm t1h",
    "vcvtsi2sh f3 5 2a 0 rvm_g t1s", "vcvtusi2sh f3 5 7b 0 rvm_g t1s",
    "vcvtsh2si f3 5 2d 0 rm_g t1h", "vcvtsh2usi f3 5 79 0 rm_g t1h", "vcvttsh2si f3 5 2c 0 rm_g t1h", "vcvttsh2usi f3 5 78 0 rm_g t1h",
    "vmovw_l 66 5 6e 0 rm t1h", "vmovw_s 66 5 7e 0 mr t1h"]
# FMA: name -> opcode, W
let EV = {}
let EV_ST = {}
func setup_evex():
    let all = []
    for l in EVEX_TABLE:
        all.append(l)
    for l in EVEX_TABLE2:
        all.append(l)
    for line in all:
        let p = line.split(" ")
        let ent = {pp: 0 if p[1] == "-" else PPNUM[parse_num("0x" .. p[1])], map: to_int(p[2]), opc: parse_num("0x" .. p[3]), w: to_int(p[4]), form: p[5], tup: p[6], ext: nil, st: nil}
        if len(p) > 7:
            if p[5] == "vmi":
                ent.ext = to_int(p[7])
            else:
                ent.st = parse_num("0x" .. p[7])
        EV[p[0]] = ent
    let ords = {"132": 0x90, "213": 0xa0, "231": 0xb0}
    let ops = {madd: 8, msub: 10, nmadd: 12, nmsub: 14}
    for fo in ops:
        for ord in ords:
            for sfx in ["ps", "pd", "ss", "sd"]:
                let scalar = sfx == "ss" or sfx == "sd"
                EV["vf" .. fo .. ord .. sfx] = {pp: 1, map: 2, opc: ords[ord] + ops[fo] + (1 if scalar else 0), w: 1 if (sfx == "pd" or sfx == "sd") else 0, form: "rvm", tup: "t1s" if scalar else "fv", ext: nil, st: nil}
    for fo in ops:
        for ord in ords:
            EV["vf" .. fo .. ord .. "ph"] = {pp: 1, map: 6, opc: ords[ord] + ops[fo], w: 0, form: "rvm", tup: "fvh", ext: nil, st: nil}
            EV["vf" .. fo .. ord .. "sh"] = {pp: 1, map: 6, opc: ords[ord] + ops[fo] + 1, w: 0, form: "rvm", tup: "t1h", ext: nil, st: nil}
    for ord in ords:
        EV["vfmaddsub" .. ord .. "ph"] = {pp: 1, map: 6, opc: ords[ord] + 6, w: 0, form: "rvm", tup: "fvh", ext: nil, st: nil}
        EV["vfmsubadd" .. ord .. "ph"] = {pp: 1, map: 6, opc: ords[ord] + 7, w: 0, form: "rvm", tup: "fvh", ext: nil, st: nil}
    for ord in ords:
        for sfx in ["ps", "pd"]:
            EV["vfmaddsub" .. ord .. sfx] = {pp: 1, map: 2, opc: ords[ord] + 6, w: 1 if sfx == "pd" else 0, form: "rvm", tup: "fv", ext: nil, st: nil}
            EV["vfmsubadd" .. ord .. sfx] = {pp: 1, map: 2, opc: ords[ord] + 7, w: 1 if sfx == "pd" else 0, form: "rvm", tup: "fv", ext: nil, st: nil}
    # vmovss / vmovsd / vmovd / vmovq
    EV["vmovss"] = {pp: 2, map: 1, opc: 0x10, w: 0, form: "rvm", tup: "t1s", ext: nil, st: 0x11}
    EV["vmovsd"] = {pp: 3, map: 1, opc: 0x10, w: 1, form: "rvm", tup: "t1s", ext: nil, st: 0x11}
    EV["vmovsh"] = {pp: 2, map: 5, opc: 0x10, w: 0, form: "rvm", tup: "t1h", ext: nil, st: 0x11}
setup_evex()

func vreg_cls(o):
    return o.k == "reg" and (o.reg.cls == "xmm" or o.reg.cls == "ymm" or o.reg.cls == "zmm")

# does the instruction need EVEX: a zmm / high register, or a mask / broadcast / rounding decoration
func needs_evex(o):
    for q in o:
        if q.k == "reg" and (q.reg.cls == "zmm" or q.reg.cls == "k" or ((q.reg.cls == "xmm" or q.reg.cls == "ymm") and q.reg.num >= 16)):
            return true
        if has(q, "deco") or q.k == "deco":
            return true
        if q.k == "mem" and q.size == 512:
            return true
    return false

func evex_ll(o):
    let ll = 0
    for q in o:
        if q.k == "reg":
            if q.reg.cls == "zmm":
                ll = 2
            elif q.reg.cls == "ymm" and ll < 1:
                ll = 1
        elif q.k == "mem" and q.size == 512:
            ll = 2
        elif q.k == "mem" and q.size == 256 and ll < 1:
            ll = 1
    return ll

# sp: pp map opc w ll regf vvvv rm imm z aaa b rc dn
func build_evex(c, sp):
    let regf = sp.regf if sp.regf != nil else 0
    let vv = sp.vvvv if sp.vvvv != nil else 0
    if c.bits != 64 and (regf >= 8 or vv >= 8):
        fail("registers 8-31 need 64-bit mode", c.line)
    let m = modrm(c, regf, sp.rm, sp.dn if sp.dn != nil else 1)
    let rmn = sp.rm.reg.num if sp.rm.k == "reg" else 0
    let r = (regf >> 3) & 1
    let r2 = (regf >> 4) & 1
    let x = m.x
    let b = m.bb
    if sp.rm.k == "reg":
        b = (rmn >> 3) & 1
        x = (rmn >> 4) & 1
    let v2 = (vv >> 4) & 1
    if sp.vx != nil:
        v2 = sp.vx
    let out = []
    let sg = sp.rm.seg if sp.rm.k == "mem" else nil
    if sg != nil:
        out.append(SEGPFX[sg])
    if m.ad != 0 and m.ad != c.bits:
        out.append(0x67)
    out.append(0x62)
    out.append(((1 - r) << 7) | ((1 - x) << 6) | ((1 - b) << 5) | ((1 - r2) << 4) | sp.map)
    out.append((sp.w << 7) | (((~vv) & 15) << 3) | 4 | sp.pp)
    let ll = sp.ll
    let bb = sp.b if sp.b != nil else 0
    if sp.rc != nil:
        ll = sp.rc
        bb = 1
    out.append(((sp.z if sp.z != nil else 0) << 7) | (ll << 5) | (bb << 4) | ((1 - v2) << 3) | (sp.aaa if sp.aaa != nil else 0))
    out.append(sp.opc)
    let mpos = len(out)
    for q in m.b:
        out.append(q)
    for q in (sp.imm if sp.imm != nil else []):
        out.append(q)
    if m.rip >= 0:
        let end = c.here + len(out)
        let rel = m.target - end
        for k in range(4):
            out[mpos + 1 + k] = (rel >> (8 * k)) & 255
    return out

func evex_n(tup, ll, w, bcst):
    let vlb = 16 << ll
    let el = 8 if w == 1 else 4
    if tup == "fv":
        return el if bcst else vlb
    if tup == "fvm":
        return vlb
    if tup == "t1s":
        return el
    if tup == "t1b":
        return 1
    if tup == "t1w" or tup == "t1h":
        return 2
    if tup == "fvh":
        return 2 if bcst else vlb
    if tup == "hvh":
        return 2 if bcst else vlb // 2
    if tup == "qvh":
        return 2 if bcst else vlb // 4
    if tup == "dh":
        return vlb // 2
    if tup == "dq":
        return vlb // 4
    if tup == "do":
        return vlb // 8
    if tup == "hvm":
        return 4 if bcst else vlb // 2
    if tup == "qvm":
        return vlb // 4
    if tup == "ovm":
        return vlb // 8
    if tup == "m128":
        return 16
    if tup == "t4":
        return 16
    if tup == "t8":
        return 32
    if tup == "n8":
        return 8
    return vlb

func evex_decos(c, o):
    let r = {aaa: 0, z: 0, bcst: 0, sae: false, rc: nil}
    for q in o:
        if has(q, "deco"):
            for d in q.deco:
                if d.starts_with("k") and len(d) == 2:
                    r.aaa = to_int(d.slice(1))
                elif d == "z":
                    r.z = 1
                elif d.starts_with("1to"):
                    r.bcst = to_int(d.slice(3))
                elif d == "sae":
                    r.sae = true
                elif d == "rn-sae":
                    r.rc = 0
                elif d == "rd-sae":
                    r.rc = 1
                elif d == "ru-sae":
                    r.rc = 2
                elif d == "rz-sae":
                    r.rc = 3
                else:
                    fail("unknown decoration {" .. d .. "}", c.line)
    return r

func h_evex(c, mn, key, o0):
    let e = EV[key]
    let o = o0.slice(0)
    # a trailing {rn-sae} / {sae} operand
    let dec = evex_decos(c, o)
    o = o.filter(q => q.k != "deco")
    let form = e.form
    if len(o) == 2 and (key == "vmovss" or key == "vmovsd" or key == "vmovsh"):
        form = "mr" if o[0].k == "mem" else "rm"
    let ll = evex_ll(o)
    let reg = nil
    let vvv = 0
    let rm = nil
    let imm = []
    let store = false
    let gw = -1
    if form == "rvm" or form == "rvmi" or form == "rvm_k" or form == "rvmi_k":
        let has_imm = form == "rvmi" or form == "rvmi_k"
        need_ops(c, mn, o, 4 if has_imm else 3)
        if len(o) == 3 and e.st != nil:
            pass
        reg = o[0].reg.num
        vvv = o[1].reg.num
        rm = o[2]
        if has_imm:
            imm = le(o[3].v, 1)
        if form == "rvm_k" or form == "rvmi_k":
            if o[0].k != "reg" or o[0].reg.cls != "k":
                fail("mask register expected", c.line)
    elif form == "rm":
        # vmovss/vmovsd with two operands load or store
        if len(o) == 2 and e.st != nil and o[0].k == "mem":
            store = true
            reg = o[1].reg.num
            rm = o[0]
        elif len(o) == 2 and e.st != nil and o[0].k == "reg" and o[1].k == "reg" and false:
            pass
        else:
            need_ops(c, mn, o, 2)
            if e.st != nil and o[0].k == "reg" and o[1].k == "reg" and (o[0].reg.cls == "xmm" and o[1].reg.cls == "xmm") and (key == "vmovaps" or key == "vmovups" or key == "vmovapd" or key == "vmovupd" or true) and false:
                pass
            reg = o[0].reg.num
            rm = o[1]
    elif form == "rmi":
        need_ops(c, mn, o, 3)
        reg = o[0].reg.num
        rm = o[1]
        imm = le(o[2].v, 1)
    elif form == "mr" or form == "mri":
        need_ops(c, mn, o, 2 if form == "mr" else 3)
        reg = o[1].reg.num
        rm = o[0]
        store = true
        if form == "mri":
            imm = le(o[2].v, 1)
    elif form == "vmi":
        need_ops(c, mn, o, 3)
        vvv = o[0].reg.num
        reg = e.ext
        rm = o[1]
        imm = le(o[2].v, 1)
    elif form == "gpr":
        need_ops(c, mn, o, 2)
        reg = o[0].reg.num
        rm = o[1]
    elif form == "rm_g":
        need_ops(c, mn, o, 2)
        reg = o[0].reg.num
        rm = o[1]
        gw = 1 if o[0].reg.bits == 64 else 0
    elif form == "rvm_g":
        need_ops(c, mn, o, 3)
        reg = o[0].reg.num
        vvv = o[1].reg.num
        rm = o[2]
        gw = 1 if ((rm.k == "reg" and rm.reg.bits == 64) or (rm.k == "mem" and rm.size == 64)) else 0
    else:
        fail("internal: bad EVEX form", c.line)
    # the 3-operand scalar moves: vmovss xmm1, xmm2, xmm3
    let opc = e.opc
    if store and e.st != nil:
        opc = e.st
    let bcst = 0
    if rm.k == "mem" and has(rm, "deco"):
        let rd = evex_decos(c, [rm])
        bcst = rd.bcst
        dec.bcst = rd.bcst
    let b = 1 if bcst > 0 else 0
    let w = e.w
    if gw >= 0:
        w = gw
    # a broadcast memory source fixes the source vector length (for narrowing conversions the destination is smaller)
    if b == 1 and rm.k == "mem" and (e.tup == "fv" or e.tup == "fvh"):
        let nb = bcst * (2 if e.tup == "fvh" else (8 if w == 1 else 4))
        ll = 0 if nb <= 16 else (1 if nb == 32 else 2)
    # the broadcast element: with W the vector is made of qwords
    let n = evex_n(e.tup, ll, w, b == 1)
    let rc = nil
    if rm.k == "reg" and dec.rc != nil:
        rc = dec.rc
    elif rm.k == "reg" and dec.sae:
        b = 1
        ll = 0
    # vector length for register-only forms comes from the widest operand; when rounding is used the length field is the rounding mode
    let sp = {pp: e.pp, map: e.map, opc: opc, w: w, ll: ll, regf: reg, vvvv: vvv, rm: rm, imm: imm, z: dec.z, aaa: dec.aaa, b: b, rc: rc, dn: n}
    return build_evex(c, sp)

func evex_or_vex(c, o, pv, key, rname, force):
    if needs_evex(o) or pv == nil:
        return h_evex(c, rname, key, o)
    try:
        return pv(c, o)
    catch e:
        return h_evex(c, rname, key, o)

func setup_evex_mnem():
    for key in EV:
        let nm = key
        if nm.ends_with("_i") or nm.ends_with("_g"):
            nm = nm.slice(0, len(nm) - 2)
        let rname = nm
        let pv = MNEM[rname] if has(MNEM, rname) else nil
        let kname = key
        if key.ends_with("_i"):
            MNEM[rname] = (c, o) => (evex_or_vex(c, o, pv, kname, rname, false) if (len(o) >= 3 and o[len(o) - 1].k == "imm") else (pv(c, o) if pv != nil else h_evex(c, rname, rname, o)))
        elif key.ends_with("_g"):
            MNEM[rname] = (c, o) => (h_evex(c, rname, kname, o) if (len(o) == 2 and o[1].k == "reg" and o[1].reg.cls == "gpr") else (pv(c, o) if pv != nil else h_evex(c, rname, rname, o)))
        else:
            MNEM[rname] = (c, o) => evex_or_vex(c, o, pv, kname, rname, false)
setup_evex_mnem()
MNEM["vmovw"] = (c, o) => h_evex(c, "vmovw", "vmovw_s" if (len(o) == 2 and (o[0].k == "mem" or (o[0].k == "reg" and o[0].reg.cls == "gpr"))) else "vmovw_l", o)

# vpcmpltd k1, zmm1, zmm2 == vpcmpd k1, zmm1, zmm2, 1
func h_vpcmp_pred(c, name, imm, o):
    let o2 = o.slice(0)
    o2.append({k: "imm", v: imm, n: 0, u: false, size: 0})
    return h_evex(c, name, name, o2)

func setup_vpcmp_pred():
    let preds = {eq: 0, lt: 1, le: 2, neq: 4, nlt: 5, nle: 6}
    for pn in preds:
        for u in ["", "u"]:
            for sz in ["b", "w", "d", "q"]:
                if pn == "eq" and u == "":
                    continue
                let base = "vpcmp" .. u .. sz
                let imm = preds[pn]
                MNEM["vpcmp" .. pn .. u .. sz] = (c, o) => h_vpcmp_pred(c, base, imm, o)
setup_vpcmp_pred()

# ---- opmask instructions (VEX encoded) -----------------------------------------------------------------
const KSZ = {w: [0, 0], b: [1, 0], q: [0, 1], d: [1, 1]}
const KBIN = {kand: 0x41, kandn: 0x42, kor: 0x45, kxnor: 0x46, kxor: 0x47, kadd: 0x4a}
func is_k(o):
    return o.k == "reg" and o.reg.cls == "k"

func h_kmov(c, mn, o):
    need_ops(c, mn, o, 2)
    let sz = KSZ[mn.slice(4)]
    let a = o[0]
    let b = o[1]
    if is_k(a) and (is_k(b) or b.k == "mem"):
        return build_vex(c, {map: 1, pp: sz[0], w: sz[1], opc: 0x90, regf: a.reg.num, rm: b})
    if a.k == "mem" and is_k(b):
        return build_vex(c, {map: 1, pp: sz[0], w: sz[1], opc: 0x91, regf: b.reg.num, rm: a})
    let gpp = sz[0]
    let gw = sz[1]
    let sfx = mn.slice(4)
    if sfx == "d" or sfx == "q":
        gpp = 3
        gw = 1 if sfx == "q" else 0
    if is_k(a) and is_gpr(b):
        return build_vex(c, {map: 1, pp: gpp, w: gw, opc: 0x92, regf: a.reg.num, rm: b})
    if is_gpr(a) and is_k(b):
        return build_vex(c, {map: 1, pp: gpp, w: gw, opc: 0x93, regf: a.reg.num, rm: b})
    fail("invalid operands for " .. mn, c.line)

func h_kbin(c, mn, o):
    need_ops(c, mn, o, 3)
    let base = mn.slice(0, len(mn) - 1)
    let sz = KSZ[mn.slice(len(mn) - 1)]
    return build_vex(c, {map: 1, pp: sz[0], w: sz[1], opc: KBIN[base], regf: o[0].reg.num, vvvv: o[1].reg.num, rm: o[2], l: 1})

func h_kun(c, mn, o):
    need_ops(c, mn, o, 3)
    let sz = {kunpckbw: [1, 0], kunpckwd: [0, 0], kunpckdq: [0, 1]}[mn]
    return build_vex(c, {map: 1, pp: sz[0], w: sz[1], opc: 0x4b, regf: o[0].reg.num, vvvv: o[1].reg.num, rm: o[2], l: 1})

func h_kun2(c, mn, base, opc, o):
    need_ops(c, mn, o, 2)
    let sz = KSZ[mn.slice(len(base))]
    return build_vex(c, {map: 1, pp: sz[0], w: sz[1], opc: opc, regf: o[0].reg.num, rm: o[1]})

func h_kshift(c, mn, o):
    need_ops(c, mn, o, 3)
    let right = mn.starts_with("kshiftr")
    let sfx = mn.slice(7)
    let opc = (0x30 if right else 0x32) + (1 if (sfx == "d" or sfx == "q") else 0)
    return build_vex(c, {map: 3, pp: 1, w: 1 if (sfx == "w" or sfx == "q") else 0, opc: opc, regf: o[0].reg.num, rm: o[1], imm: le(o[2].v, 1)})

func setup_kmask():
    for s in ["w", "b", "d", "q"]:
        let sfx = s
        MNEM["kmov" .. sfx] = (c, o) => h_kmov(c, "kmov" .. sfx, o)
        for b in KBIN:
            let bn = b
            MNEM[bn .. sfx] = (c, o) => h_kbin(c, bn .. sfx, o)
        MNEM["knot" .. sfx] = (c, o) => h_kun2(c, "knot" .. sfx, "knot", 0x44, o)
        MNEM["kortest" .. sfx] = (c, o) => h_kun2(c, "kortest" .. sfx, "kortest", 0x98, o)
        MNEM["ktest" .. sfx] = (c, o) => h_kun2(c, "ktest" .. sfx, "ktest", 0x99, o)
        MNEM["kshiftl" .. sfx] = (c, o) => h_kshift(c, "kshiftl" .. sfx, o)
        MNEM["kshiftr" .. sfx] = (c, o) => h_kshift(c, "kshiftr" .. sfx, o)
    for nm in ["kunpckbw", "kunpckwd", "kunpckdq"]:
        MNEM[nm] = (c, o) => h_kun(c, nm, o)
setup_kmask()


# ---- gather / scatter (VSIB addressing) ---------------------------------------------------------------
const GATHER = {vpgatherdd: [0x90, 0], vpgatherdq: [0x90, 1], vpgatherqd: [0x91, 0], vpgatherqq: [0x91, 1], vgatherdps: [0x92, 0], vgatherdpd: [0x92, 1], vgatherqps: [0x93, 0], vgatherqpd: [0x93, 1]}
const SCATTER = {vpscatterdd: [0xa0, 0], vpscatterdq: [0xa0, 1], vpscatterqd: [0xa1, 0], vpscatterqq: [0xa1, 1], vscatterdps: [0xa2, 0], vscatterdpd: [0xa2, 1], vscatterqps: [0xa3, 0], vscatterqpd: [0xa3, 1]}
func vsib_ll(data, mem):
    let ll = 0
    for r in [data.reg, mem.index]:
        if r.cls == "zmm":
            ll = 2
        elif r.cls == "ymm" and ll < 1:
            ll = 1
    return ll

func h_gather(c, mn, o):
    let e = GATHER[mn]
    if len(o) == 3:
        if o[1].k != "mem" or not o[1].vsib:
            fail("invalid operands for " .. mn, c.line)
        return build_vex(c, {map: 2, pp: 1, opc: e[0], w: e[1], regf: o[0].reg.num, vvvv: o[2].reg.num, rm: o[1], l: 1 if vsib_ll(o[0], o[1]) == 1 else 0})
    need_ops(c, mn, o, 2)
    if o[1].k != "mem" or not o[1].vsib or not has(o[0], "deco"):
        fail("invalid operands for " .. mn, c.line)
    let dec = evex_decos(c, [o[0]])
    if dec.aaa == 0:
        fail("a gather needs a mask register ({k1})", c.line)
    return build_evex(c, {pp: 1, map: 2, opc: e[0], w: e[1], ll: vsib_ll(o[0], o[1]), regf: o[0].reg.num, vvvv: 0, vx: (o[1].index.num >> 4) & 1, rm: o[1], aaa: dec.aaa, dn: 8 if e[1] == 1 else 4})

func h_scatter(c, mn, o):
    let e = SCATTER[mn]
    need_ops(c, mn, o, 2)
    if o[0].k != "mem" or not o[0].vsib or not has(o[0], "deco"):
        fail("invalid operands for " .. mn, c.line)
    let dec = evex_decos(c, [o[0]])
    if dec.aaa == 0:
        fail("a scatter needs a mask register ({k1})", c.line)
    return build_evex(c, {pp: 1, map: 2, opc: e[0], w: e[1], ll: vsib_ll(o[1], o[0]), regf: o[1].reg.num, vvvv: 0, vx: (o[0].index.num >> 4) & 1, rm: o[0], aaa: dec.aaa, dn: 8 if e[1] == 1 else 4})

func setup_gather():
    for nm in GATHER:
        MNEM[nm] = (c, o) => h_gather(c, nm, o)
    for nm in SCATTER:
        MNEM[nm] = (c, o) => h_scatter(c, nm, o)
setup_gather()

# ---- statements ---------------------------------------------------------------------------------------
func is_kw(w):
    return REG_OR_KW(w)

func subst_defs(toks, defs):
    if len(defs) == 0:
        return toks
    for round in range(8):
        let out = []
        let changed = false
        for t in toks:
            if t[0] == "i" and has(defs, t[1]):
                for d in defs[t[1]]:
                    out.append(d)
                changed = true
            else:
                out.append(t)
        toks = out
        if not changed:
            break
    return toks

func parse_stmt(toks, ln, id):
    let st = {line: ln, id: id, label: nil, times: nil, pfx: [], mn: nil, ops: [], equ: nil}
    let i = 0
    if len(toks) > 0 and toks[0][0] == "i":
        let nxt = toks[1] if len(toks) > 1 else nil
        if nxt != nil and nxt[0] == "o" and nxt[1] == ":":
            st.label = toks[0][1]
            i = 2
        elif not is_kw(toks[0][1]) and (nxt == nil or (nxt[0] == "i" and ["db", "dw", "dd", "dq", "resb", "resw", "resd", "resq", "equ", "times", "incbin"].contains(nxt[1]))):
            st.label = toks[0][1]
            i = 1
    let rest = toks.slice(i)
    if len(rest) == 0:
        return st
    if rest[0][0] == "i" and rest[0][1] == "equ":
        st.equ = rest.slice(1)
        return st
    if rest[0][0] == "i" and rest[0][1] == "times":
        let j = 1
        while j < len(rest) and not (rest[j][0] == "i" and is_kw(rest[j][1])):
            j += 1
        st.times = rest.slice(1, j)
        rest = rest.slice(j)
    while len(rest) > 0 and rest[0][0] == "i" and has(PREFIXES, rest[0][1]):
        st.pfx.append(PREFIXES[rest[0][1]])
        rest = rest.slice(1)
    if len(rest) == 0:
        return st
    if rest[0][0] != "i":
        fail("instruction expected", ln)
    st.mn = rest[0][1]
    st.ops = split_commas(rest.slice(1))
    return st

# split macro arguments at top-level commas (not inside brackets, parentheses or quotes)
func split_macro_args(text):
    let args = []
    let cur = ""
    let depth = 0
    let q = ""
    for k in range(len(text)):
        let ch = text.slice(k, k + 1)
        if q != "":
            cur = cur .. ch
            if ch == q:
                q = ""
        elif ch == "'" or ch == "\"":
            q = ch
            cur = cur .. ch
        elif ch == "[" or ch == "(":
            depth += 1
            cur = cur .. ch
        elif ch == "]" or ch == ")":
            depth -= 1
            cur = cur .. ch
        elif ch == "," and depth == 0:
            args.append(cur.trim())
            cur = ""
        else:
            cur = cur .. ch
    if cur.trim() != "" or len(args) > 0:
        args.append(cur.trim())
    return args

func pp_val(st, text, ln):
    let c0 = {syms: {}, prev: {}, cn: {}, undef: [], last: "", here: 0, org0: 0, line: ln, bits: 16}
    return eval_toks(c0, subst_defs(tokenize(text.trim(), ln), st.defs)).v

# find `op` in text outside of << >> pairs; -1 if absent
func pp_find_op(text, op):
    let n = len(text)
    let k = 0
    while k + len(op) <= n:
        let two = text.slice(k, k + 2) if k + 2 <= n else ""
        if two == "<<" or two == ">>":
            k += 2
            continue
        if text.slice(k, k + len(op)) == op:
            return k
        k += 1
    return -1

func pp_cond(st, text, ln):
    let t = text.trim()
    let i = pp_find_op(t, "||")
    if i >= 0:
        return pp_cond(st, t.slice(0, i), ln) or pp_cond(st, t.slice(i + 2), ln)
    i = pp_find_op(t, "&&")
    if i >= 0:
        return pp_cond(st, t.slice(0, i), ln) and pp_cond(st, t.slice(i + 2), ln)
    for op in ["==", "!=", "<=", ">=", "<", ">", "="]:
        i = pp_find_op(t, op)
        if i >= 0:
            let l = pp_val(st, t.slice(0, i), ln)
            let r = pp_val(st, t.slice(i + len(op)), ln)
            if op == "==" or op == "=":
                return l == r
            if op == "!=":
                return l != r
            if op == "<=":
                return l <= r
            if op == ">=":
                return l >= r
            if op == "<":
                return l < r
            return l > r
    if t.starts_with("!"):
        return not pp_cond(st, t.slice(1), ln)
    return pp_val(st, t, ln) != 0

# Preprocess `items` (a list of [line, text]) into statements. Handles %define %undef %assign %if/%elif/%else/%endif
# %ifdef/%ifndef %macro/%endmacro %rep/%endrep %include (opts.includes: name -> source text).
func pp_run(st, items, depth):
    if depth > 64:
        fail("preprocessor nesting too deep", items[0][0] if len(items) > 0 else 0)
    let n = len(items)
    let k = 0
    # conditional stack: each entry {on: bool, taken: bool, parent: bool}
    let cs = []
    let active = true
    while k < n:
        let ln = items[k][0]
        let raw = items[k][1]
        k += 1
        let trimmed = raw.trim()
        let w0 = ""
        let rest = ""
        if trimmed.starts_with("%"):
            let sp = trimmed.find(" ")
            let sp2 = trimmed.find("\t")
            if sp < 0 or (sp2 >= 0 and sp2 < sp):
                sp = sp2
            w0 = trimmed if sp < 0 else trimmed.slice(0, sp)
            rest = "" if sp < 0 else trimmed.slice(sp + 1).trim()
            w0 = w0.lower()
        # ---- conditionals (always tracked, even when inactive) ----
        if w0 == "%if" or w0 == "%ifdef" or w0 == "%ifndef":
            let v = false
            if active:
                if w0 == "%if":
                    v = pp_cond(st, rest, ln)
                elif w0 == "%ifdef":
                    v = has(st.defs, rest)
                else:
                    v = not has(st.defs, rest)
            cs.append({parent: active, taken: v})
            active = active and v
            continue
        if w0 == "%elif" or w0 == "%elifdef" or w0 == "%elifndef":
            if len(cs) == 0:
                fail(w0 .. " without %if", ln)
            let top = cs[len(cs) - 1]
            if top.parent and not top.taken:
                let v = false
                if w0 == "%elif":
                    v = pp_cond(st, rest, ln)
                elif w0 == "%elifdef":
                    v = has(st.defs, rest)
                else:
                    v = not has(st.defs, rest)
                top.taken = v
                active = v
            else:
                active = false
            continue
        if w0 == "%else":
            if len(cs) == 0:
                fail("%else without %if", ln)
            let top = cs[len(cs) - 1]
            active = top.parent and not top.taken
            top.taken = true
            continue
        if w0 == "%endif":
            if len(cs) == 0:
                fail("%endif without %if", ln)
            active = cs[len(cs) - 1].parent
            cs.pop()
            continue
        if not active:
            # still need to skip nested macro/rep bodies safely: they only matter when active
            continue
        # ---- %macro ... %endmacro ----
        if w0 == "%macro":
            let hp = rest.split(" ").filter(x => len(x) > 0)
            if len(hp) < 1:
                fail("%macro needs a name", ln)
            let body = []
            let closed = false
            while k < n:
                let bt = items[k][1].trim().lower()
                if bt == "%endmacro" or bt.starts_with("%endmacro "):
                    closed = true
                    k += 1
                    break
                body.append(items[k])
                k += 1
            if not closed:
                fail("%macro without %endmacro", ln)
            let lo = 0
            let hi = 0
            if len(hp) >= 2:
                let rng = hp[1].split("-")
                lo = to_int(rng[0])
                hi = lo if len(rng) == 1 else (99 if rng[1] == "*" else to_int(rng[1]))
            st.macros[hp[0].lower()] = {lo: lo, hi: hi, body: body}
            continue
        if w0 == "%rep":
            let cnt = pp_val(st, rest, ln)
            let body = []
            let nest = 1
            while k < n:
                let bt = items[k][1].trim().lower()
                if bt == "%rep" or bt.starts_with("%rep "):
                    nest += 1
                elif bt == "%endrep":
                    nest -= 1
                    if nest == 0:
                        k += 1
                        break
                body.append(items[k])
                k += 1
            if nest != 0:
                fail("%rep without %endrep", ln)
            for r in range(cnt):
                pp_run(st, body, depth + 1)
            continue
        if w0 == "%include":
            let nm = rest
            if len(nm) >= 2 and (nm.slice(0, 1) == "\"" or nm.slice(0, 1) == "'"):
                nm = nm.slice(1, len(nm) - 1)
            if not has(st.includes, nm):
                fail("%include '" .. nm .. "': not found (pass it in opts.includes)", ln)
            let sub = []
            let ls = st.includes[nm].split("\n")
            for q in range(len(ls)):
                sub.append([ln, ls[q]])
            pp_run(st, sub, depth + 1)
            continue
        if w0 == "" and (trimmed.lower().starts_with("struc ") or trimmed.lower().starts_with("istruc ")):
            # struc NAME ... endstruc: NAME.field equ offset, NAME_size; istruc NAME / at NAME.field, data / iend
            let isi = trimmed.lower().starts_with("istruc")
            let nm = trimmed.slice(7 if isi else 6).trim()
            let body = []
            let endkw = "iend" if isi else "endstruc"
            let closed = false
            while k < n:
                let bt = items[k][1].trim()
                if bt.lower() == endkw:
                    closed = true
                    k += 1
                    break
                body.append(items[k])
                k += 1
            if not closed:
                fail(("istruc" if isi else "struc") .. " without " .. endkw, ln)
            let sub = []
            if not isi:
                let off = 0
                for it in body:
                    let t = it[1].trim()
                    let semi = t.find(";")
                    if semi >= 0:
                        t = t.slice(0, semi).trim()
                    if t == "":
                        continue
                    let words = t.split(" ").filter(x => len(x) > 0)
                    let fld = words[0]
                    if fld.ends_with(":"):
                        fld = fld.slice(0, len(fld) - 1)
                    let restw = words.slice(1)
                    if len(words) >= 1 and words[0].lower().starts_with("alignb"):
                        let al = pp_val(st, words.slice(1).join(" "), it[0])
                        off = (off + al - 1) // al * al
                        continue
                    if len(restw) < 2:
                        fail("a struc member is 'name resX count'", it[0])
                    let unit = {resb: 1, resw: 2, resd: 4, resq: 8, rest: 10, reso: 16}[restw[0].lower()]
                    if unit == nil:
                        fail("a struc member needs resb/resw/resd/resq/rest/reso", it[0])
                    let cnt = pp_val(st, restw.slice(1).join(" "), it[0])
                    sub.append([it[0], nm .. (fld if fld.starts_with(".") else "." .. fld) .. " equ " .. to_string(off)])
                    off += unit * cnt
                sub.append([ln, nm .. "_size equ " .. to_string(off)])
            else:
                st.mid += 1
                let lab = "__is" .. to_string(st.mid)
                sub.append([ln, lab .. ":"])
                for it in body:
                    let t = it[1].trim()
                    if t.lower().starts_with("at "):
                        let rest2 = t.slice(3).trim()
                        let cm = rest2.find(",")
                        if cm < 0:
                            fail("at needs 'at field, data'", it[0])
                        sub.append([it[0], "times (" .. rest2.slice(0, cm).trim() .. ") - ($ - " .. lab .. ") db 0"])
                        sub.append([it[0], rest2.slice(cm + 1).trim()])
                    elif t != "":
                        fail("only 'at' lines are allowed inside istruc", it[0])
                sub.append([ln, "times (" .. nm .. "_size) - ($ - " .. lab .. ") db 0"])
            pp_run(st, sub, depth + 1)
            continue
        if w0 == "%define":
            let hp = rest.split(" ").filter(x => len(x) > 0)
            if len(hp) < 1:
                fail("%define needs a name", ln)
            st.defs[hp[0]] = tokenize(hp.slice(1).join(" "), ln)
            continue
        if w0 == "%undef":
            if has(st.defs, rest):
                st.defs[rest] = nil
            continue
        if w0 == "%assign":
            let hp = rest.split(" ").filter(x => len(x) > 0)
            if len(hp) < 2:
                fail("%assign needs a name and a value", ln)
            let c0 = {syms: {}, prev: {}, cn: {}, undef: [], last: "", here: 0, org0: 0, line: ln, bits: 16}
            let v = eval_toks(c0, subst_defs(tokenize(hp.slice(1).join(" "), ln), st.defs))
            st.defs[hp[0]] = [["n", v.v]]
            continue
        if w0 != "":
            fail("unsupported preprocessor directive '" .. w0 .. "'", ln)
        # ---- macro invocation ----
        let mt = trimmed
        let label = ""
        let colon = mt.find(":")
        if colon > 0 and not mt.slice(0, colon).contains(" "):
            label = mt.slice(0, colon + 1)
            mt = mt.slice(colon + 1).trim()
        let nm_end = mt.find(" ")
        let mname = (mt if nm_end < 0 else mt.slice(0, nm_end)).lower()
        if mname != "" and has(st.macros, mname):
            let m = st.macros[mname]
            let args = split_macro_args("" if nm_end < 0 else mt.slice(nm_end + 1))
            if len(args) < m.lo or len(args) > m.hi:
                fail("macro '" .. mname .. "' takes " .. to_string(m.lo) .. " argument(s), got " .. to_string(len(args)), ln)
            st.mid += 1
            let sub = []
            if label != "":
                sub.append([ln, label])
            for it in m.body:
                let t = it[1]
                t = t.replace("%%", "@@M@@" .. to_string(st.mid) .. "_")
                for ai in range(len(args)):
                    t = t.replace("%" .. to_string(len(args) - ai), args[len(args) - ai - 1])
                t = t.replace("%0", to_string(len(args)))
                t = t.replace("@@M@@", "__m")
                sub.append([ln, t])
            pp_run(st, sub, depth + 1)
            continue
        let toks = subst_defs(tokenize(raw, ln), st.defs)
        if len(toks) >= 3 and toks[0][0] == "o" and toks[0][1] == "[" and toks[len(toks) - 1][0] == "o" and toks[len(toks) - 1][1] == "]" and toks[1][0] == "i" and DIRECTIVES.contains(toks[1][1]):
            toks = toks.slice(1, len(toks) - 1)
        if len(toks) == 0:
            continue
        st.stmts.append(parse_stmt(toks, ln, st.id))
        st.id += 1
    if len(cs) > 0:
        fail("%if without %endif", items[n - 1][0] if n > 0 else 0)

func parse_source(src, defs, includes):
    let lines = src.split("\n")
    let items = []
    for k in range(len(lines)):
        items.append([k + 1, lines[k]])
    let st = {defs: defs, macros: {}, includes: includes, stmts: [], id: 0, mid: 0}
    pp_run(st, items, 0)
    return st.stmts

# ---- passes --------------------------------------------------------------------------------------------
func data_bytes(c, st, unit):
    let out = []
    for toks in st.ops:
        if len(toks) == 1 and toks[0][0] == "s":
            let sb = toks[0][1]
            for i in range(len(sb)):
                out.append(sb[i])
            let pad = (unit - len(sb) % unit) % unit
            for i in range(pad):
                out.append(0)
        else:
            let v = eval_toks(c, toks)
            for b in le(v.v, unit):
                out.append(b)
    return out

func encode_body(c, st):
    let mn = st.mn
    let out = nil
    if mn == "db" or mn == "dw" or mn == "dd" or mn == "dq":
        out = data_bytes(c, st, {db: 1, dw: 2, dd: 4, dq: 8}[mn])
    elif mn == "resb" or mn == "resw" or mn == "resd" or mn == "resq":
        let unit = {resb: 1, resw: 2, resd: 4, resq: 8}[mn]
        let n = eval_toks(c, st.ops[0]).v * unit
        out = []
        for i in range(n):
            out.append(0)
    elif mn == "align" or mn == "alignb":
        let n = eval_toks(c, st.ops[0]).v
        let fill = 0x90 if mn == "align" else 0
        if len(st.ops) > 1:
            let ft = st.ops[1]
            if len(ft) > 0 and ft[0][0] == "i" and ft[0][1] == "db":
                ft = ft.slice(1)
            fill = eval_toks(c, ft).v
        out = []
        if n > 0:
            let pad = (n - (c.here % n)) % n
            for i in range(pad):
                out.append(fill & 255)
    elif mn == "incbin":
        # incbin "name"[, skip[, count]]: bytes come from opts.files (name -> array of bytes, or a string)
        let nm = st.ops[0][0][1] if len(st.ops) > 0 and len(st.ops[0]) == 1 and st.ops[0][0][0] == "s" else nil
        if nm == nil:
            fail("incbin needs a file name string", c.line)
        if not has(c.files, nm):
            fail("incbin '" .. nm .. "': not found (pass it in opts.files)", c.line)
        let data = c.files[nm]
        let bytes = []
        for i in range(len(data)):
            bytes.append(data[i] & 255)
        let skip = eval_toks(c, st.ops[1]).v if len(st.ops) > 1 else 0
        let cnt = eval_toks(c, st.ops[2]).v if len(st.ops) > 2 else len(bytes) - skip
        out = bytes.slice(skip, skip + cnt)
    else:
        let ops = []
        for toks in st.ops:
            ops.append(parse_operand(c, toks))
        if has(MNEM, mn):
            out = MNEM[mn](c, ops)
        elif has(SIMPLE, mn):
            if len(ops) > 0:
                fail("'" .. mn .. "' takes no operands", c.line)
            if (mn == "into" and c.bits == 64) or ((mn == "swapgs" or mn == "sysretq" or mn == "iretq" or mn == "retfq") and c.bits != 64):
                fail("'" .. mn .. "' is not valid in " .. to_string(c.bits) .. "-bit mode", c.line)
            out = SIMPLE[mn].copy()
        elif has(SIZED, mn):
            out = h_str_ops(c, mn)
        else:
            fail("unknown instruction '" .. mn .. "'", c.line)
    return out

func exec_body(c, st):
    let mn = st.mn
    if mn == nil:
        return nil
    if mn == "bits" or mn == "use16" or mn == "use32" or mn == "use64":
        let n = 16 if mn == "use16" else (32 if mn == "use32" else (64 if mn == "use64" else eval_toks(c, st.ops[0]).v))
        if n != 16 and n != 32 and n != 64:
            fail("bits must be 16, 32 or 64", c.line)
        c.bits = n
        return nil
    if mn == "org":
        if c.obj:
            return nil
        let v = eval_toks(c, st.ops[0]).v
        c.org = v
        if len(c.out) == 0:
            c.org0 = v
        return nil
    if mn == "default":
        if len(st.ops) > 0 and len(st.ops[0]) > 0:
            c.default_rel = st.ops[0][0][1] == "rel"
        return nil
    if mn == "section" or mn == "segment":
        if c.obj:
            obj_section(c, st)
        return nil
    if mn == "global" or mn == "extern" or mn == "cpu" or mn == "absolute":
        return nil
    if c.obj and (mn == "align" or mn == "alignb"):
        let sc = c.secs[c.cur]
        let av = eval_toks(c, st.ops[0]).v
        if av > sc.align:
            sc.align = av
    if c.relpass:
        c.track = []
    let out = encode_body(c, st)
    let refs = c.track
    c.track = nil
    if refs != nil and len(refs) > 0:
        for f in obj_scan(c, st, out, refs):
            for i in range(f[1]):
                out[f[0] + i] = 0
    if len(st.pfx) > 0:
        out = cat(st.pfx, out)
    for b in out:
        c.out.append(b)
    return nil

func run_pass(c, stmts):
    c.out = []
    c.syms = {}
    c.undef = []
    c.last = ""
    c.bits = c.bits0
    c.org = c.org_init
    c.org0 = c.org_init
    c.default_rel = false
    if c.obj:
        for nm in c.order:
            c.secs[nm].buf = []
            c.secs[nm].rels = []
        c.cur = ""
        for nm in c.ext:
            c.syms[nm] = c.ext[nm]
            c.cn[nm] = 1
        obj_enter(c, ".text", [])
    for st in stmts:
        c.line = st.line
        c.sid = st.id
        c.titer = 0
        c.here = c.org + len(c.out)
        if st.label != nil:
            let name = st.label
            if name.starts_with(".") and not name.starts_with(".."):
                name = c.last .. name
            else:
                c.last = name
            if has(c.syms, name):
                fail("label '" .. name .. "' redefined", st.line)
            if st.equ != nil:
                let v = eval_toks(c, st.equ)
                c.syms[name] = v.v
                c.cn[name] = v.n
                continue
            c.syms[name] = c.here
        if st.times != nil:
            let cnt = eval_toks(c, st.times).v
            for it in range(cnt):
                c.titer = it
                c.here = c.org + len(c.out)
                exec_body(c, st)
        else:
            exec_body(c, st)

func same_syms(a, b):
    if len(a) != len(b):
        return false
    for k, v in a:
        if not has(b, k) or b[k] != v:
            return false
    return true

# the assembler state; opts.obj turns on the sections / relocation machinery used by elf_object
func asm_run(src, opts, obj):
    let defs = {}
    if has(opts, "defines"):
        for k, v in opts.defines:
            defs[k] = [["n", v]]
    let stmts = parse_source(src, defs, opts.includes if has(opts, "includes") else {})
    let c = {files: opts.files if has(opts, "files") else {}, bits0: opts.bits if has(opts, "bits") else 16, org_init: opts.org if has(opts, "org") else 0, prev: {}, syms: {}, cn: {},
             jsz: {}, out: [], undef: [], last: "", line: 0, here: 0, org: 0, org0: 0, bits: 16, sid: 0, titer: 0, default_rel: false,
             obj: obj, pert: {}, track: nil, relpass: false, secs: {}, order: [], cur: "", ext: {}, glob: [], gtype: {}}
    if obj:
        obj_prescan(c, stmts)
    let done = false
    for iter in range(60):
        run_pass(c, stmts)
        if same_syms(c.syms, c.prev):
            done = true
            break
        c.prev = c.syms
    if not done:
        fail("could not resolve label addresses (the code does not converge)")
    if len(c.undef) > 0:
        fail("undefined symbol '" .. c.undef[0] .. "'")
    if obj:
        c.relpass = true
        run_pass(c, stmts)
        c.relpass = false
    return c

# assemble(source, {bits: 16, org: 0, defines: {NAME: value}}) -> {bytes, symbols, size, bits}
# {arch: "arm64"} (or "aarch64") assembles AArch64 instead (see asm_a64): -> {bytes, symbols, size, base}
export func assemble(src, opts = {}):
    if has(opts, "arch"):
        if opts.arch == "arm64" or opts.arch == "aarch64":
            return asm_a64.assemble(src, opts)
        if opts.arch != "x86" and opts.arch != "x86_64" and opts.arch != "x64":
            throw error("ValueError", "unknown arch '" .. to_string(opts.arch) .. "' (x86_64 or arm64)")
    let c = asm_run(src, opts, false)
    return {bytes: c.out, symbols: c.syms, size: len(c.out), bits: c.bits, org: c.org_init}

# a boot sector helper: pads to 510 bytes and appends the 0x55 0xAA signature
export func boot_sector(src, opts = {}):
    let o = {bits: 16, org: 0x7c00}
    for k, v in opts:
        o[k] = v
    let r = assemble(src .. "\n times 510 - ($ - $$) db 0\n dw 0xaa55\n", o)
    return r

# assembler source -> a callable C-ABI function (x86-64 and AArch64 hosts, each in its own assembly; needs --allow-ffi and --allow-asm):
#   asm.function("lea rax, [rdi+rsi]\nret", "int64_t(int64_t, int64_t)")
export func function(src, decl):
    if ffi.abi() == "aarch64":
        return asm_a64.function(src, decl)
    if ffi.abi() != "x86_64":
        throw error("RuntimeError", "asm.function needs an x86-64 or AArch64 host; assemble for the target and pass the bytes to ffi.asm")
    return ffi.asm(assemble(src, {bits: 64}).bytes, decl)


# ---- executable images ---------------------------------------------------------------------------------
func u16(v):
    return le(v, 2)
func u32(v):
    return le(v, 4)
func u64(v):
    return le(v, 8)
func pad_to(out, n):
    while len(out) < n:
        out.append(0)

func entry_of(r, opts, dflt):
    if has(opts, "entry"):
        let e = opts.entry
        if e == to_int(e) if false else false:
            return e
        if has(r.symbols, e):
            return r.symbols[e]
        fail("entry symbol '" .. to_string(e) .. "' is not defined")
    if has(r.symbols, "_start"):
        return r.symbols["_start"]
    return dflt

# elf_exec(src, opts) -> {bytes, symbols, entry}: a statically linked Linux ELF executable with one PT_LOAD segment (R+X, +W with
# opts.writable) holding the code at opts.base (default 0x400000 / 0x08048000 in 32-bit). The entry point is the label `_start`, or opts.entry.
# opts.bits is 64 (default) or 32; opts.bss adds zero-filled memory after the file image; opts.defines is passed to the assembler.
export func elf_exec(src, opts = {}):
    let bits = opts.bits if has(opts, "bits") else 64
    if bits != 64 and bits != 32:
        fail("elf_exec: bits must be 32 or 64")
    let base = opts.base if has(opts, "base") else (0x400000 if bits == 64 else 0x08048000)
    let hdr = 64 + 56 if bits == 64 else 52 + 32
    let ao = {bits: bits, org: base + hdr}
    if has(opts, "defines"):
        ao.defines = opts.defines
    if has(opts, "includes"):
        ao.includes = opts.includes
    if has(opts, "files"):
        ao.files = opts.files
    let r = assemble(src, ao)
    let entry = entry_of(r, opts, base + hdr)
    let filesz = hdr + len(r.bytes)
    let memsz = filesz + (opts.bss if has(opts, "bss") else 0)
    let flags = 7 if (has(opts, "writable") and opts.writable) else 5
    let out = []
    # e_ident
    out = cat(out, [0x7f, 0x45, 0x4c, 0x46, 2 if bits == 64 else 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0])
    if bits == 64:
        out = cat(out, u16(2), u16(0x3e), u32(1), u64(entry), u64(64), u64(0), u32(0), u16(64), u16(56), u16(1), u16(64), u16(0), u16(0))
        out = cat(out, u32(1), u32(flags), u64(0), u64(base), u64(base), u64(filesz), u64(memsz), u64(0x1000))
    else:
        out = cat(out, u16(2), u16(3), u32(1), u32(entry), u32(52), u32(0), u32(0), u16(52), u16(32), u16(1), u16(40), u16(0), u16(0))
        out = cat(out, u32(1), u32(0), u32(base), u32(base), u32(filesz), u32(memsz), u32(flags), u32(0x1000))
    out = cat(out, r.bytes)
    return {bytes: out, symbols: r.symbols, entry: entry, size: len(out)}

# pe_exec(src, opts) -> {bytes, symbols, entry}: a PE32+ (bits 64, default) or PE32 image with one RWX section `.text` at RVA 0x1000.
# opts.subsystem: 3 console (default), 2 GUI, 10 EFI application (then the machine is x86-64 / i386 as usual); opts.base: image base
# (default 0x140000000 / 0x400000); the entry point is `_start` or opts.entry. There is no import table: code talks to the system through
# raw syscalls, or (EFI) through the firmware tables.
export func pe_exec(src, opts = {}):
    let bits = opts.bits if has(opts, "bits") else 64
    if bits != 64 and bits != 32:
        fail("pe_exec: bits must be 32 or 64")
    let base = opts.base if has(opts, "base") else (0x140000000 if bits == 64 else 0x400000)
    let ao = {bits: bits, org: base + 0x1000}
    if has(opts, "defines"):
        ao.defines = opts.defines
    if has(opts, "includes"):
        ao.includes = opts.includes
    if has(opts, "files"):
        ao.files = opts.files
    let r = assemble(src, ao)
    let entry = entry_of(r, opts, base + 0x1000)
    let subsystem = opts.subsystem if has(opts, "subsystem") else 3
    let raw = (len(r.bytes) + 0x1ff) // 0x200 * 0x200
    if raw == 0:
        raw = 0x200
    let vsize = len(r.bytes) + (opts.bss if has(opts, "bss") else 0)
    let simg = (0x1000 + vsize + 0xfff) // 0x1000 * 0x1000
    let out = [0x4d, 0x5a]
    pad_to(out, 0x3c)
    out = cat(out, u32(0x40))                                   # e_lfanew
    out = cat(out, [0x50, 0x45, 0, 0])                          # "PE\0\0"
    let optsz = 240 if bits == 64 else 224
    out = cat(out, u16(0x8664 if bits == 64 else 0x14c), u16(1), u32(0), u32(0), u32(0), u16(optsz), u16(0x22 if bits == 64 else 0x102))
    # optional header
    out = cat(out, u16(0x20b if bits == 64 else 0x10b), [14, 0], u32(raw), u32(0), u32(0), u32(entry - base), u32(0x1000))
    if bits == 64:
        out = cat(out, u64(base))
    else:
        out = cat(out, u32(0x2000), u32(base))
    out = cat(out, u32(0x1000), u32(0x200), u16(6), u16(0), u16(0), u16(0), u16(6), u16(0), u32(0), u32(simg), u32(0x200), u32(0), u16(subsystem), u16(0x8160 if subsystem != 10 else 0x0140))
    if bits == 64:
        out = cat(out, u64(0x100000), u64(0x1000), u64(0x100000), u64(0x1000))
    else:
        out = cat(out, u32(0x100000), u32(0x1000), u32(0x100000), u32(0x1000))
    out = cat(out, u32(0), u32(16))
    for i in range(16):
        out = cat(out, u32(0), u32(0))
    # section header
    out = cat(out, [0x2e, 0x74, 0x65, 0x78, 0x74, 0, 0, 0], u32(vsize), u32(0x1000), u32(raw), u32(0x200), u32(0), u32(0), u16(0), u16(0), u32(0xe0000060))
    pad_to(out, 0x200)
    out = cat(out, r.bytes)
    pad_to(out, 0x200 + raw)
    return {bytes: out, symbols: r.symbols, entry: entry, size: len(out)}


# ---- ELF relocatable objects ---------------------------------------------------------------------------
# elf_object assembles every section at its own far-away base address (OBJ_SBASE + n * OBJ_SSTEP) and every extern symbol at a made-up
# address (OBJ_EBASE + n * OBJ_ESTEP). Relocations are found by perturbation: each statement that mentions a label is encoded again with the
# label moved by OBJ_DELTA (bytes that follow it are an absolute or pc-relative field) and again with the statement moved by OBJ_DELTA (the
# field then depends on the location: pc-relative). References to a label of the same section that are pc-relative need no relocation.
const OBJ_SBASE = 0x10000000
const OBJ_SSTEP = 0x08000000
const OBJ_EBASE = 0x70000000
const OBJ_ESTEP = 0x10000
const OBJ_DELTA = 0x01010101

func obj_prescan(c, stmts):
    for st in stmts:
        if st.mn == "extern":
            for toks in st.ops:
                if len(toks) > 0 and toks[0][0] == "i":
                    if not has(c.ext, toks[0][1]):
                        c.ext[toks[0][1]] = OBJ_EBASE + len(c.ext) * OBJ_ESTEP
        elif st.mn == "global":
            for toks in st.ops:
                if len(toks) > 0 and toks[0][0] == "i":
                    let nm = toks[0][1]
                    if not c.glob.contains(nm):
                        c.glob.append(nm)
                    if len(toks) >= 3 and toks[1][1] == ":":
                        c.gtype[nm] = 2 if toks[2][1] == "function" else (1 if toks[2][1] == "data" else 0)

func obj_enter(c, name, toks):
    if not has(c.secs, name):
        if len(c.order) >= 12:
            fail("too many sections", c.line)
        let fl = 2
        let ty = 1
        let al = 16
        if name.starts_with(".text"):
            fl = 6
        elif name.starts_with(".data"):
            fl = 3
        elif name.starts_with(".bss"):
            fl = 3
            ty = 8
        elif name.starts_with(".rodata"):
            fl = 2
        let idx = len(c.order)
        c.secs[name] = {name: name, idx: idx, buf: [], base: OBJ_SBASE + idx * OBJ_SSTEP, align: al, flags: fl, type: ty, rels: []}
        c.order.append(name)
    let sc = c.secs[name]
    let i = 0
    while i < len(toks):
        let t = toks[i]
        if t[0] == "i":
            let a = t[1].lower()
            if a == "exec":
                sc.flags = sc.flags | 4
            elif a == "noexec":
                sc.flags = sc.flags & ~4
            elif a == "write":
                sc.flags = sc.flags | 1
            elif a == "nowrite":
                sc.flags = sc.flags & ~1
            elif a == "alloc":
                sc.flags = sc.flags | 2
            elif a == "noalloc":
                sc.flags = sc.flags & ~2
            elif a == "progbits":
                sc.type = 1
            elif a == "nobits":
                sc.type = 8
            elif a == "align" and i + 2 < len(toks) and toks[i + 1][1] == "=":
                sc.align = toks[i + 2][1]
                i += 2
        i += 1
    c.cur = name
    c.out = sc.buf
    c.org = sc.base
    c.org0 = sc.base

func obj_section(c, st):
    if len(st.ops) == 0 or len(st.ops[0]) == 0 or st.ops[0][0][0] != "i":
        fail("section needs a name", c.line)
    obj_enter(c, st.ops[0][0][1], st.ops[0].slice(1))

# which section does an address belong to (index into c.order), or -1 (an extern / absolute value)
func obj_sec_of(c, addr):
    if addr < OBJ_SBASE or addr >= OBJ_EBASE:
        return -1
    let k = (addr - OBJ_SBASE) // OBJ_SSTEP
    if k >= len(c.order):
        return -1
    return k

func obj_symval(c, nm):
    return c.syms[nm] if has(c.syms, nm) else c.prev[nm]

func rd_le(b, p, w):
    let v = 0
    for i in range(w):
        v = v | (b[p + i] << (8 * i))
    return v

func sx32(v):
    v = v & 0xffffffff
    return v - 0x100000000 if v >= 0x80000000 else v

# finds the relocations of one encoded statement (body: the bytes before any rep / lock prefix)
func obj_scan(c, st, body, refs):
    let names = []
    for r in refs:
        if not names.contains(r):
            names.append(r)
    let here0 = c.here
    c.track = nil
    let moved = nil
    c.here = here0 + OBJ_DELTA
    try:
        moved = encode_body(c, st)
    catch e:
        moved = nil
    c.here = here0
    let zeroed = []
    if moved == nil or len(moved) != len(body):
        return zeroed
    let fields = {}
    let order = []
    for nm in names:
        c.pert = {}
        c.pert[nm] = OBJ_DELTA
        let o1 = nil
        try:
            o1 = encode_body(c, st)
        catch e:
            o1 = nil
        c.pert = {}
        if o1 == nil or len(o1) != len(body):
            continue
        let p = 0
        while p < len(body):
            if o1[p] == body[p]:
                p += 1
                continue
            let q = 0
            while p + q < len(body) and o1[p + q] != body[p + q]:
                q += 1
            let w = 4
            let mn = st.mn
            if mn == "db":
                w = 1
            elif mn == "dw":
                w = 2
            elif mn == "dd":
                w = 4
            elif mn == "dq":
                w = 8
            elif q < 4:
                w = q
            elif p >= 2 and body[p - 1] >= 0xb8 and body[p - 1] <= 0xbf and (body[p - 2] & 0xf8) == 0x48 and len(body) == p + 8:
                w = 8
            if w != 1 and w != 2 and w != 4 and w != 8:
                fail("unsupported relocation width in '" .. st.mn .. "'", c.line)
            if p + w > len(body):
                fail("cannot place a relocation in '" .. st.mn .. "'", c.line)
            if not has(fields, p):
                fields[p] = {w: w, ds: []}
                order.append(p)
            let d = rd_le(o1, p, w) - rd_le(body, p, w)
            if w == 4:
                d = sx32(d)
            fields[p].ds.append([nm, d])
            p += w
    order.sort()
    for p in order:
        let f = fields[p]
        let w = f.w
        let tot = 0
        for e in f.ds:
            tot += e[1]
        if len(f.ds) > 1 and tot == 0:
            continue
        if len(f.ds) != 1 or f.ds[0][1] != OBJ_DELTA:
            fail("unsupported relocation expression in '" .. st.mn .. "' (only symbol + constant, or symbol - location)", c.line)
        let nm = f.ds[0][0]
        let pc = moved[p] != body[p] or (w > 1 and rd_le(moved, p, w) != rd_le(body, p, w))
        let s0 = obj_symval(c, nm)
        let ext = has(c.ext, nm)
        let k = obj_sec_of(c, s0)
        let cur = c.secs[c.cur]
        if pc and not ext and k == cur.idx:
            continue
        if not ext and k < 0:
            fail("symbol '" .. nm .. "' is not relocatable", c.line)
        let v0 = rd_le(body, p, w)
        let paddr = here0 + len(st.pfx) + p
        let add = 0
        let ty = 0
        if pc:
            if w != 4:
                fail("only 32-bit pc-relative relocations are supported", c.line)
            add = sx32(v0) - s0 + paddr
            ty = 2
            let b1 = body[p - 1] if p >= 1 else 0
            let b2 = body[p - 2] if p >= 2 else 0
            if (b1 == 0xe8 or b1 == 0xe9) or (b2 == 0x0f and (b1 & 0xf0) == 0x80):
                ty = 4
        else:
            add = v0 - s0
            if w == 8:
                ty = 1
            elif w == 4:
                ty = 10 if (st.mn == "dd") else 11
            elif w == 2:
                ty = 12
            else:
                ty = 14
        cur.rels.append({off: paddr - cur.base, sym: nm, ext: ext, sec: k, s0: s0, type: ty, add: add})
        zeroed.append([p, w])
    return zeroed

func strtab_add(t, s):
    let off = len(t)
    for i in range(len(s)):
        t.append(s[i])
    t.append(0)
    return off

func align_to(out, n):
    while len(out) % n != 0:
        out.append(0)

# elf_object(src, opts) -> {bytes, sections, symbols}: a relocatable x86-64 ELF object (ET_REL) for ld / cc. `section .text` / `.data` / `.bss` /
# `.rodata` / any name (attributes exec write alloc progbits nobits align=N) select the section; `global name[:function|:data]` exports a label;
# `extern name` imports one. Labels of other sections, globals and externs referenced by instructions or data become .rela relocations
# (R_X86_64_PC32 / PLT32 for pc-relative fields and branches, 32S / 32 / 64 for absolute ones). opts: bits (64), defines, includes, files.
# Link with `ld` or `cc -no-pie` (absolute 32-bit relocations are not allowed in PIE executables; rip-relative code is).
export func elf_object(src, opts = {}):
    let o = {bits: 64}
    for k, v in opts:
        o[k] = v
    if o.bits != 64:
        fail("elf_object: only 64-bit objects are supported")
    let c = asm_run(src, o, true)
    let n = len(c.order)
    let secs = []
    for nm in c.order:
        secs.append(c.secs[nm])
    # symbol table: null, one section symbol per section, then the globals and the externs
    let strt = [0]
    let syms = []
    syms.append(cat(u32(0), [0, 0], u16(0), u64(0), u64(0)))
    for sc in secs:
        syms.append(cat(u32(0), [3, 0], u16(1 + sc.idx), u64(0), u64(0)))
    let nlocal = len(syms)
    let gidx = {}
    for nm in c.glob:
        if has(c.ext, nm):
            continue
        if not (has(c.syms, nm) or has(c.prev, nm)):
            fail("global symbol '" .. nm .. "' is not defined")
        let v = obj_symval(c, nm)
        let cn = c.cn[nm] if has(c.cn, nm) else 1
        let shndx = 0xfff1
        let val = v
        if cn != 0:
            let k = obj_sec_of(c, v)
            if k < 0:
                fail("global symbol '" .. nm .. "' is not in a section")
            shndx = 1 + k
            val = v - secs[k].base
        gidx[nm] = len(syms)
        syms.append(cat(u32(strtab_add(strt, nm)), [0x10 | (c.gtype[nm] if has(c.gtype, nm) else 0), 0], u16(shndx), u64(val), u64(0)))
    for nm in c.ext:
        gidx[nm] = len(syms)
        syms.append(cat(u32(strtab_add(strt, nm)), [0x10, 0], u16(0), u64(0), u64(0)))
    # section header layout: null, user sections, .note.GNU-stack, .rela.* (one per section with relocations), .symtab, .strtab, .shstrtab
    let relsecs = []
    for sc in secs:
        if len(sc.rels) > 0:
            relsecs.append(sc)
    let i_note = n + 1
    let i_symtab = n + 2 + len(relsecs)
    let i_strtab = i_symtab + 1
    let i_shstr = i_symtab + 2
    let shstr = [0]
    let out = []
    pad_to(out, 64)
    let hdrs = []
    hdrs.append(cat(u32(0), u32(0), u64(0), u64(0), u64(0), u64(0), u32(0), u32(0), u64(0), u64(0)))
    for sc in secs:
        align_to(out, sc.align if sc.align > 0 else 1)
        let off = len(out)
        if sc.type != 8:
            out = cat(out, sc.buf)
        hdrs.append(cat(u32(strtab_add(shstr, sc.name)), u32(sc.type), u64(sc.flags), u64(0), u64(off), u64(len(sc.buf)), u32(0), u32(0), u64(sc.align), u64(0)))
    hdrs.append(cat(u32(strtab_add(shstr, ".note.GNU-stack")), u32(1), u64(0), u64(0), u64(len(out)), u64(0), u32(0), u32(0), u64(1), u64(0)))
    # relocation sections
    for sc in relsecs:
        align_to(out, 8)
        let off = len(out)
        for r in sc.rels:
            let si = gidx[r.sym] if (r.ext or has(gidx, r.sym)) else 1 + r.sec
            let add = r.add
            if not (r.ext or has(gidx, r.sym)):
                add = r.add + (r.s0 - secs[r.sec].base)
            out = cat(out, u64(r.off), u64((si << 32) | r.type), u64(add))
        hdrs.append(cat(u32(strtab_add(shstr, ".rela" .. sc.name)), u32(4), u64(0x40), u64(0), u64(off), u64(len(sc.rels) * 24), u32(i_symtab), u32(1 + sc.idx), u64(8), u64(24)))
    align_to(out, 8)
    let off = len(out)
    for sy in syms:
        out = cat(out, sy)
    hdrs.append(cat(u32(strtab_add(shstr, ".symtab")), u32(2), u64(0), u64(0), u64(off), u64(len(syms) * 24), u32(i_strtab), u32(nlocal), u64(8), u64(24)))
    off = len(out)
    out = cat(out, strt)
    hdrs.append(cat(u32(strtab_add(shstr, ".strtab")), u32(3), u64(0), u64(0), u64(off), u64(len(strt)), u32(0), u32(0), u64(1), u64(0)))
    let nm_shstr = strtab_add(shstr, ".shstrtab")
    off = len(out)
    out = cat(out, shstr)
    hdrs.append(cat(u32(nm_shstr), u32(3), u64(0), u64(0), u64(off), u64(len(shstr)), u32(0), u32(0), u64(1), u64(0)))
    align_to(out, 8)
    let shoff = len(out)
    for h in hdrs:
        out = cat(out, h)
    let hd = cat([0x7f, 0x45, 0x4c, 0x46, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0], u16(1), u16(0x3e), u32(1), u64(0), u64(0), u64(shoff), u32(0), u16(64), u16(0), u16(0), u16(64), u16(len(hdrs)), u16(i_shstr))
    for i in range(64):
        out[i] = hd[i]
    let names = []
    for sc in secs:
        names.append({name: sc.name, size: len(sc.buf)})
    let rcount = 0
    for sc in secs:
        rcount += len(sc.rels)
    return {bytes: out, sections: names, relocs: rcount, size: len(out)}
