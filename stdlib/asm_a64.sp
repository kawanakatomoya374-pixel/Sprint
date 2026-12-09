# asm_a64: an AArch64 (ARMv8-A) assembler written in Sprint, producing flat binary.
#
#   import asm_a64
#   let r = asm_a64.assemble("add x0, x0, x1\nret", {base: 0})
#   r.bytes      # array of ints 0..255 (little endian)
#   r.symbols    # table: label -> address
#
# GNU / LLVM syntax: labels (also numeric 1: / 1b / 1f), `//` `;` `@` and /* */ comments, directives .byte .hword .word .quad .ascii .asciz
# .align .balign .p2align .space .zero .equ .set (the others that only describe sections are ignored), expressions with
# + - * / % << >> & | ^ ~ and parentheses, `.` for the current address.
# Instructions: integer data processing (add/sub, logical with bitmask immediates, move wide, bitfield, shifts, multiply/divide,
# conditional select/compare), branches, loads and stores (all addressing modes, pairs, exclusive/acquire/release, LSE atomics), scalar
# floating point (arithmetic, convert, compare, fmov), system instructions, and a core set of Advanced SIMD.
# Nothing here needs a capability: the result is data. ffi.asm runs it on an AArch64 host.
import ffi

const CONDS = {eq: 0, ne: 1, cs: 2, hs: 2, cc: 3, lo: 3, mi: 4, pl: 5, vs: 6, vc: 7, hi: 8, ls: 9, ge: 10, lt: 11, gt: 12, le: 13, al: 14, nv: 15}

func fail(msg, ln = 0):
    if ln > 0:
        throw error("AsmError", "line " .. to_string(ln) .. ": " .. msg)
    throw error("AsmError", msg)

func is_digit(ch):
    return ch >= 48 and ch <= 57

func is_idstart(ch):
    return (ch >= 97 and ch <= 122) or (ch >= 65 and ch <= 90) or ch == 95 or ch == 46 or ch == 36

func is_idchar(ch):
    return is_idstart(ch) or is_digit(ch)

func digit_val(ch):
    if ch >= 48 and ch <= 57:
        return ch - 48
    if ch >= 97 and ch <= 102:
        return ch - 87
    if ch >= 65 and ch <= 70:
        return ch - 55
    return 99

func trim(s):
    let a = 0
    let b = len(s)
    while a < b and (s[a] == 32 or s[a] == 9 or s[a] == 13):
        a += 1
    while b > a and (s[b - 1] == 32 or s[b - 1] == 9 or s[b - 1] == 13):
        b -= 1
    return s.slice(a, b)

# ---- registers -------------------------------------------------------------------------------------
# a general register: {n, x: 64-bit, sp: named sp/wsp, zr: named xzr/wzr}
func parse_gpr(l):
    let n = len(l)
    if l == "sp":
        return {n: 31, x: true, sp: true, zr: false}
    if l == "wsp":
        return {n: 31, x: false, sp: true, zr: false}
    if l == "xzr":
        return {n: 31, x: true, sp: false, zr: true}
    if l == "wzr":
        return {n: 31, x: false, sp: false, zr: true}
    if l == "fp":
        return {n: 29, x: true, sp: false, zr: false}
    if l == "lr":
        return {n: 30, x: true, sp: false, zr: false}
    if n >= 2 and n <= 3 and (l[0] == 120 or l[0] == 119):
        let v = 0
        for i in range(1, n):
            if not is_digit(l[i]):
                return nil
            v = v * 10 + l[i] - 48
        if v > 30:
            return nil
        return {n: v, x: l[0] == 120, sp: false, zr: false}
    return nil

# a scalar FP / SIMD register b0 h0 s0 d0 q0: {n, bits}
func parse_fpr(l):
    let n = len(l)
    if n < 2 or n > 3:
        return nil
    let bits = 0
    if l[0] == 98:
        bits = 8
    elif l[0] == 104:
        bits = 16
    elif l[0] == 115:
        bits = 32
    elif l[0] == 100:
        bits = 64
    elif l[0] == 113:
        bits = 128
    else:
        return nil
    let v = 0
    for i in range(1, n):
        if not is_digit(l[i]):
            return nil
        v = v * 10 + l[i] - 48
    if v > 31:
        return nil
    return {n: v, bits: bits}

# a vector register v0, v0.4s, v0.s[1]: {n, arr: "4s" or "", lane: int or -1, esz: element bits (0 if none)}
func parse_vec(l):
    let n = len(l)
    if n < 2 or l[0] != 118:
        return nil
    let i = 1
    let v = 0
    while i < n and is_digit(l[i]):
        v = v * 10 + l[i] - 48
        i += 1
    if i == 1 or v > 31:
        return nil
    let arr = ""
    let lane = -1
    if i < n and l[i] == 46:
        let j = i + 1
        while j < n and l[j] != 91:
            j += 1
        arr = l.slice(i + 1, j)
        if j < n:
            if l[n - 1] != 93:
                return nil
            let t = l.slice(j + 1, n - 1)
            lane = 0
            if len(t) == 0:
                return nil
            for k in range(len(t)):
                if not is_digit(t[k]):
                    return nil
                lane = lane * 10 + t[k] - 48
        i = n
    if i != n:
        return nil
    let esz = 0
    let cnt = 0
    if len(arr) > 0:
        let d = 0
        let k = 0
        while k < len(arr) and is_digit(arr[k]):
            d = d * 10 + arr[k] - 48
            k += 1
        let ch = arr.slice(k, len(arr))
        if k == 0 and len(ch) == 1:
            cnt = 0
        elif not (ch == "b" or ch == "h" or ch == "s" or ch == "d" or ch == "q"):
            return nil
        if ch == "b":
            esz = 8
        elif ch == "h":
            esz = 16
        elif ch == "s":
            esz = 32
        elif ch == "d":
            esz = 64
        elif ch == "q":
            esz = 128
        cnt = d
    return {n: v, arr: arr, lane: lane, esz: esz, cnt: cnt}

# ---- expressions -----------------------------------------------------------------------------------
func tok_expr(s, ln):
    let toks = []
    let i = 0
    let n = len(s)
    while i < n:
        let ch = s[i]
        if ch == 32 or ch == 9:
            i += 1
        elif is_digit(ch):
            let j = i
            while j < n and (is_idchar(s[j])):
                j += 1
            let w = s.slice(i, j).lower().replace("_", "")
            if (w.ends_with("b") or w.ends_with("f")) and not w.starts_with("0x") and not w.starts_with("0b") and len(w) > 1 and all_digits(w.slice(0, len(w) - 1)):
                toks.append(["l", w])
            else:
                let v = parse_num(w)
                if v == nil:
                    fail("bad number '" .. w .. "'", ln)
                toks.append(["n", v])
            i = j
        elif ch == 39:
            if i + 2 < n and s[i + 2] == 39:
                toks.append(["n", s[i + 1]])
                i += 3
            else:
                fail("bad character literal", ln)
        elif is_idstart(ch):
            let j = i + 1
            while j < n and is_idchar(s[j]):
                j += 1
            toks.append(["i", s.slice(i, j)])
            i = j
        elif (ch == 60 or ch == 62) and i + 1 < n and s[i + 1] == ch:
            toks.append(["o", s.slice(i, i + 2)])
            i += 2
        elif "+-*/%&|^~()".contains(s.slice(i, i + 1)):
            toks.append(["o", s.slice(i, i + 1)])
            i += 1
        else:
            fail("unexpected character '" .. s.slice(i, i + 1) .. "'", ln)
    return toks

func all_digits(s):
    if len(s) == 0:
        return false
    for i in range(len(s)):
        if not is_digit(s[i]):
            return false
    return true

func parse_num(s):
    let base = 10
    if s.starts_with("0x"):
        base = 16
        s = s.slice(2)
    elif s.starts_with("0b"):
        base = 2
        s = s.slice(2)
    elif len(s) > 1 and s[0] == 48 and all_digits(s):
        base = 8
        s = s.slice(1)
    if len(s) == 0:
        return nil
    let v = 0
    for i in range(len(s)):
        let d = digit_val(s[i])
        if d >= base:
            return nil
        if base == 16:
            v = (v << 4) | d
        elif base == 2:
            v = (v << 1) | d
        elif base == 8:
            v = (v << 3) | d
        else:
            v = v * 10 + d
    return v

func ex_peek(x):
    return x.t[x.p] if x.p < len(x.t) else nil

func ex_is(x, o):
    let t = ex_peek(x)
    return t != nil and t[0] == "o" and t[1] == o

func sym_value(c, x, name):
    if name == ".":
        return c.pc
    if has(c.syms, name):
        return c.syms[name]
    if c.pass2:
        fail("undefined symbol '" .. name .. "'", c.ln)
    return 0

func num_label(c, w):
    let dir = w.slice(len(w) - 1)
    let key = w.slice(0, len(w) - 1)
    if not has(c.nlab, key):
        if c.pass2:
            fail("undefined local label '" .. w .. "'", c.ln)
        return 0
    let lst = c.nlab[key]
    if dir == "b":
        let best = nil
        for e in lst:
            if e[0] <= c.si:
                best = e[1]
        if best == nil:
            fail("undefined local label '" .. w .. "'", c.ln)
        return best
    for e in lst:
        if e[0] > c.si:
            return e[1]
    if c.pass2:
        fail("undefined local label '" .. w .. "'", c.ln)
    return 0

func ex_prim(c, x):
    let t = ex_peek(x)
    if t == nil:
        fail("expression expected", c.ln)
    x.p += 1
    if t[0] == "n":
        return t[1]
    if t[0] == "l":
        return num_label(c, t[1])
    if t[0] == "i":
        return sym_value(c, x, t[1])
    if t[0] == "o" and t[1] == "(":
        let v = ex_or(c, x)
        if not ex_is(x, ")"):
            fail("')' expected", c.ln)
        x.p += 1
        return v
    fail("bad expression", c.ln)

func ex_unary(c, x):
    if ex_is(x, "-"):
        x.p += 1
        return 0 - ex_unary(c, x)
    if ex_is(x, "+"):
        x.p += 1
        return ex_unary(c, x)
    if ex_is(x, "~"):
        x.p += 1
        return ~ex_unary(c, x)
    return ex_prim(c, x)

func ex_mul(c, x):
    let v = ex_unary(c, x)
    while ex_is(x, "*") or ex_is(x, "/") or ex_is(x, "%"):
        let o = ex_peek(x)[1]
        x.p += 1
        let r = ex_unary(c, x)
        if o == "*":
            v = v * r
        else:
            if r == 0:
                fail("division by zero", c.ln)
            if o == "/":
                v = v // r
            else:
                v = v % r
    return v

func ex_add(c, x):
    let v = ex_mul(c, x)
    while ex_is(x, "+") or ex_is(x, "-"):
        let o = ex_peek(x)[1]
        x.p += 1
        let r = ex_mul(c, x)
        v = v + r if o == "+" else v - r
    return v

func ex_shift(c, x):
    let v = ex_add(c, x)
    while ex_is(x, "<<") or ex_is(x, ">>"):
        let o = ex_peek(x)[1]
        x.p += 1
        let r = ex_add(c, x)
        if r < 0 or r > 63:
            fail("shift count out of range", c.ln)
        v = v << r if o == "<<" else v >> r
    return v

func ex_and(c, x):
    let v = ex_shift(c, x)
    while ex_is(x, "&"):
        x.p += 1
        v = v & ex_shift(c, x)
    return v

func ex_xor(c, x):
    let v = ex_and(c, x)
    while ex_is(x, "^"):
        x.p += 1
        v = v ^ ex_and(c, x)
    return v

func ex_or(c, x):
    let v = ex_xor(c, x)
    while ex_is(x, "|"):
        x.p += 1
        v = v | ex_xor(c, x)
    return v

func eval_str(c, s):
    s = trim(s)
    if s.starts_with("#"):
        s = trim(s.slice(1))
    # :lo12:sym / :abs_g0:sym style relocation operators
    if s.starts_with(":"):
        let e = s.slice(1).find(":", 0)
        if e < 0:
            fail("bad relocation operator", c.ln)
        let kind = s.slice(1, e + 1).lower()
        let v = eval_str(c, s.slice(e + 2))
        if kind == "lo12":
            return v & 0xfff
        if kind == "abs_g0" or kind == "abs_g0_nc":
            return v & 0xffff
        if kind == "abs_g1" or kind == "abs_g1_nc":
            return (v >> 16) & 0xffff
        if kind == "abs_g2" or kind == "abs_g2_nc":
            return (v >> 32) & 0xffff
        if kind == "abs_g3":
            return (v >> 48) & 0xffff
        fail("unsupported relocation operator ':" .. kind .. ":'", c.ln)
    let x = {t: tok_expr(s, c.ln), p: 0}
    if len(x.t) == 0:
        fail("operand expected", c.ln)
    let v = ex_or(c, x)
    if x.p < len(x.t):
        fail("unexpected '" .. to_string(x.t[x.p][1]) .. "' in expression", c.ln)
    return v

# ---- operands --------------------------------------------------------------------------------------
# split at the commas outside [] {} ()
func split_ops(s):
    let out = []
    let depth = 0
    let st = 0
    let i = 0
    let n = len(s)
    while i < n:
        let ch = s[i]
        if ch == 91 or ch == 123 or ch == 40:
            depth += 1
        elif ch == 93 or ch == 125 or ch == 41:
            depth -= 1
        elif ch == 44 and depth == 0:
            out.append(trim(s.slice(st, i)))
            st = i + 1
        i += 1
    let last = trim(s.slice(st))
    if len(last) > 0 or len(out) > 0:
        out.append(last)
    return out

func parse_mod(l):
    # lsl #3 / sxtw / uxtw #2 / msl #8
    let sp = l.find(" ", 0)
    let nm = l if sp < 0 else l.slice(0, sp)
    if not ["lsl", "lsr", "asr", "ror", "msl", "uxtb", "uxth", "uxtw", "uxtx", "sxtb", "sxth", "sxtw", "sxtx"].contains(nm):
        return nil
    return {op: nm, amt: nil if sp < 0 else trim(l.slice(sp + 1))}

func parse_operand(s, ln):
    let l = s.lower()
    let o = {s: s, l: l, r: nil, f: nil, v: nil, mem: nil, mod: nil, list: nil}
    if len(l) > 0 and l[0] == 91:
        o.mem = parse_mem(s, ln)
        return o
    if len(l) > 0 and l[0] == 123:
        o.list = parse_list(s, ln)
        return o
    o.r = parse_gpr(l)
    if o.r == nil:
        o.f = parse_fpr(l)
        if o.f == nil:
            o.v = parse_vec(l)
            if o.v == nil:
                o.mod = parse_mod(l)
    return o

# [base {, #imm | , reg {, mod}}] {!}
func parse_mem(s, ln):
    let e = s.find("]", 0)
    if e < 0:
        fail("']' expected", ln)
    let tail = trim(s.slice(e + 1))
    let inner = split_ops(s.slice(1, e))
    let m = {base: nil, imm: nil, reg: nil, mod: nil, pre: false}
    if len(inner) == 0:
        fail("memory operand expected", ln)
    m.base = parse_gpr(inner[0].lower())
    if m.base == nil or not m.base.x or m.base.zr:
        fail("64-bit base register expected", ln)
    if tail == "!":
        m.pre = true
    elif len(tail) > 0:
        fail("bad memory operand", ln)
    if len(inner) >= 2:
        let r = parse_gpr(inner[1].lower())
        if r != nil:
            m.reg = r
            if len(inner) >= 3:
                m.mod = parse_mod(inner[2].lower())
                if m.mod == nil:
                    fail("bad index modifier '" .. inner[2] .. "'", ln)
        else:
            m.imm = inner[1]
    return m

# {v0.16b, v1.16b} or {v0.16b-v3.16b} or {v0.s}[1]
func parse_list(s, ln):
    let e = s.find("}", 0)
    if e < 0:
        fail("'}' expected", ln)
    let inner = s.slice(1, e)
    let tail = trim(s.slice(e + 1))
    let regs = []
    if inner.contains("-"):
        let ab = inner.split("-")
        let a = parse_vec(trim(ab[0]).lower())
        let b = parse_vec(trim(ab[1]).lower())
        if a == nil or b == nil:
            fail("bad register list", ln)
        let n = (b.n - a.n) % 32
        for k in range(n + 1):
            regs.append({n: (a.n + k) % 32, arr: a.arr, lane: -1, esz: a.esz, cnt: a.cnt})
    else:
        for p in inner.split(","):
            let v = parse_vec(trim(p).lower())
            if v == nil:
                fail("bad register list element '" .. trim(p) .. "'", ln)
            regs.append(v)
    let lane = -1
    if len(tail) > 0:
        if tail[0] != 91 or tail[len(tail) - 1] != 93:
            fail("bad register list", ln)
        lane = to_int(trim(tail.slice(1, len(tail) - 1)))
    return {regs: regs, lane: lane}

# ---- encoding helpers --------------------------------------------------------------------------------
func gpr(c, o, what = "register"):
    if o.r == nil:
        fail(what .. " expected, got '" .. o.s .. "'", c.ln)
    if o.r.sp:
        fail("sp is not allowed here", c.ln)
    return o.r

# a register that may be sp but not the zero register
func gpr_sp(c, o):
    if o.r == nil:
        fail("register expected, got '" .. o.s .. "'", c.ln)
    if o.r.zr:
        fail("the zero register is not allowed here", c.ln)
    return o.r

func imm(c, o):
    return eval_str(c, o.s)

func is_imm(o):
    return o.r == nil and o.f == nil and o.v == nil and o.mem == nil and o.list == nil and o.mod == nil

func need(c, ops, lo, hi = nil):
    let h = lo if hi == nil else hi
    if len(ops) < lo or len(ops) > h:
        fail("wrong number of operands", c.ln)

func sfb(r):
    return 0x80000000 if r.x else 0

func same_size(c, a, b):
    if a.x != b.x:
        fail("register sizes differ", c.ln)

func range_check(c, v, lo, hi, what):
    if v < lo or v > hi:
        fail(what .. " out of range (" .. to_string(lo) .. ".." .. to_string(hi) .. "): " .. to_string(v), c.ln)

func cond_of(c, o):
    if not has(CONDS, o.l):
        fail("condition code expected, got '" .. o.s .. "'", c.ln)
    return CONDS[o.l]

func inv_cond(cc):
    return cc ^ 1

# the branch offset in instructions: target - pc, checked
func branch_off(c, o, bits):
    let t = imm(c, o)
    let d = t - c.pc
    if d % 4 != 0:
        fail("branch target is not 4-byte aligned", c.ln)
    d = d // 4
    let lim = 1 << (bits - 1)
    if d < 0 - lim or d >= lim:
        fail("branch target out of range", c.ln)
    return d & ((1 << bits) - 1)

# ---- bitmask immediates -----------------------------------------------------------------------------
# a logical immediate as [N, immr, imms], or nil when v is not encodable (for 32-bit operands v is taken modulo 2^32)
func bitmask_enc(v, is64):
    let size = 64 if is64 else 32
    if not is64:
        if v < -2147483648 or v > 0xffffffff:
            return nil
        v = v & 0xffffffff
        if v == 0 or v == 0xffffffff:
            return nil
    elif v == 0 or v == -1:
        return nil
    let e = 2
    while e <= size:
        let m = -1 if e == 64 else (1 << e) - 1
        let elem = v & m
        # does the element repeat to fill size bits?
        let ok = true
        if e < size:
            let rep = 0
            let k = 0
            while k < size:
                rep = rep | (elem << k)
                k += e
            ok = rep == v
        if ok:
            # count the ones, then find the rotation that makes them a low run
            let n = 0
            for b in range(e):
                if (elem >> b) & 1 == 1:
                    n += 1
            if n > 0 and n < e:
                let run = ~((-1) << n)
                for r in range(e):
                    # rotate run right by r within e bits
                    let rot = run
                    if r > 0:
                        rot = ((run >> r) | (run << (e - r))) & m
                    if rot == elem:
                        let imms = ((0 - 2 * e) & 0x3f) | (n - 1)
                        return [1 if e == 64 else 0, r, imms]
        e = e * 2
    return nil

# ---- floating point immediates -----------------------------------------------------------------------
func fp_imm8(v):
    for i in range(256):
        let r = ((i >> 4) & 7) ^ 4
        let e = r - 3
        let f = 1.0 + (i & 15) / 16.0
        let p = 1.0
        if e >= 0:
            for k in range(e):
                p = p * 2.0
        else:
            for k in range(0 - e):
                p = p / 2.0
        let val = f * p
        if (i >> 7) & 1 == 1:
            val = 0.0 - val
        if val == v:
            return i
    return nil

# ---- integer data processing ------------------------------------------------------------------------------
func zr_op(x):
    return {s: "xzr" if x else "wzr", l: "xzr" if x else "wzr", r: {n: 31, x: x, sp: false, zr: true}, f: nil, v: nil, mem: nil, mod: nil, list: nil}

func shift_code(c, nm):
    if nm == "lsl":
        return 0
    if nm == "lsr":
        return 1
    if nm == "asr":
        return 2
    if nm == "ror":
        return 3
    fail("shift operator expected", c.ln)

const EXTENDS = {uxtb: 0, uxth: 1, uxtw: 2, uxtx: 3, sxtb: 4, sxth: 5, sxtw: 6, sxtx: 7}

func mod_amt(c, mod):
    if mod.amt == nil:
        return 0
    return eval_str(c, mod.amt)

func h_addsub(c, mn, ops):
    need(c, ops, 3, 4)
    let op = 1 if mn.starts_with("sub") else 0
    let S = 1 if mn.ends_with("s") else 0
    if ops[0].r == nil or ops[1].r == nil:
        fail("register expected", c.ln)
    let rd = ops[0].r
    let rn = ops[1].r
    same_size(c, rd, rn)
    let base = (op << 30) | (S << 29) | sfb(rd)
    let o2 = ops[2]
    if S == 1 and rd.sp:
        fail("sp is not allowed as the destination here", c.ln)
    if o2.r != nil:
        let rm = o2.r
        if rm.sp:
            fail("sp is not allowed here", c.ln)
        let mod = nil
        if len(ops) == 4:
            mod = ops[3].mod
            if mod == nil:
                fail("shift or extend expected", c.ln)
        let ext = mod != nil and has(EXTENDS, mod.op)
        if rn.sp or (rd.sp and S == 0):
            ext = true
        if mod != nil and not ext and mod.op == "ror":
            fail("ror is not allowed here", c.ln)
        if ext:
            if rn.zr or (rd.zr and S == 0):
                fail("the zero register is not allowed here", c.ln)
            let opt = 0
            let amt = 0
            if mod == nil or mod.op == "lsl":
                opt = 3 if rd.x else 2
                if mod != nil and mod.op != "lsl":
                    fail("extend expected", c.ln)
            else:
                opt = EXTENDS[mod.op]
            if mod != nil:
                if mod.op != "lsl" and not has(EXTENDS, mod.op):
                    fail("extend expected", c.ln)
                amt = mod_amt(c, mod)
            range_check(c, amt, 0, 4, "extend amount")
            let wantx = opt == 3 or opt == 7
            if rm.x != wantx:
                fail("extended register has the wrong size", c.ln)
            return 0x0B200000 | base | (rm.n << 16) | (opt << 13) | (amt << 10) | (rn.n << 5) | rd.n
        same_size(c, rd, rm)
        let sh = 0
        let amt = 0
        if mod != nil:
            sh = shift_code(c, mod.op)
            amt = mod_amt(c, mod)
        range_check(c, amt, 0, 63 if rd.x else 31, "shift amount")
        return 0x0B000000 | base | (sh << 22) | (rm.n << 16) | (amt << 10) | (rn.n << 5) | rd.n
    if not is_imm(o2):
        fail("register or immediate expected, got '" .. o2.s .. "'", c.ln)
    if rn.zr or (rd.zr and S == 0):
        fail("the zero register is not allowed here", c.ln)
    let v = imm(c, o2)
    if v < 0 and v >= -0xfff000 and len(ops) == 3:   # add with a negative immediate is a sub (and the other way round)
        v = 0 - v
        base = base ^ (1 << 30)
    let sh = 0
    if len(ops) == 4:
        let mod = ops[3].mod
        if mod == nil or mod.op != "lsl":
            fail("lsl #0 or lsl #12 expected", c.ln)
        let a = mod_amt(c, mod)
        if a == 12:
            sh = 1
        elif a != 0:
            fail("lsl #0 or lsl #12 expected", c.ln)
    elif v > 0xfff and (v & 0xfff) == 0 and (v >> 12) <= 0xfff:
        sh = 1
        v = v >> 12
    if v < 0 or v > 0xfff:
        fail("immediate out of range (0..4095, optionally shifted by 12): " .. to_string(v), c.ln)
    return 0x11000000 | base | (sh << 22) | (v << 10) | (rn.n << 5) | rd.n

const LOGIC = {and: [0, 0], bic: [0, 1], orr: [1, 0], orn: [1, 1], eor: [2, 0], eon: [2, 1], ands: [3, 0], bics: [3, 1]}

func h_logic(c, mn, ops):
    need(c, ops, 3, 4)
    let e = LOGIC[mn]
    let opc = e[0]
    let inv = e[1]
    if ops[0].r == nil:
        fail("register expected", c.ln)
    let rd = ops[0].r
    let rn = gpr(c, ops[1])
    same_size(c, rd, rn)
    let o2 = ops[2]
    if o2.r != nil:
        if rd.sp:
            fail("sp is not allowed here", c.ln)
        let rm = o2.r
        same_size(c, rd, rm)
        let sh = 0
        let amt = 0
        if len(ops) == 4:
            let mod = ops[3].mod
            if mod == nil or has(EXTENDS, mod.op) or mod.op == "msl":
                fail("shift expected", c.ln)
            sh = shift_code(c, mod.op)
            amt = mod_amt(c, mod)
        range_check(c, amt, 0, 63 if rd.x else 31, "shift amount")
        return 0x0A000000 | (opc << 29) | sfb(rd) | (sh << 22) | (inv << 21) | (rm.n << 16) | (amt << 10) | (rn.n << 5) | rd.n
    if not is_imm(o2) or len(ops) == 4:
        fail("register or bitmask immediate expected", c.ln)
    let v = imm(c, o2)
    if inv == 1:
        v = ~v
    let b = bitmask_enc(v, rd.x)
    if b == nil:
        fail("immediate is not a valid bitmask: " .. to_string(imm(c, o2)), c.ln)
    if opc == 3 and rd.sp:
        fail("sp is not allowed as the destination here", c.ln)
    return 0x12000000 | (opc << 29) | sfb(rd) | (b[0] << 22) | (b[1] << 16) | (b[2] << 10) | (rn.n << 5) | rd.n

func h_movwide(c, mn, ops):
    need(c, ops, 2, 3)
    let rd = gpr(c, ops[0])
    let v = imm(c, ops[1])
    let sh = 0
    if len(ops) == 3:
        let mod = ops[2].mod
        if mod == nil or mod.op != "lsl":
            fail("lsl expected", c.ln)
        sh = mod_amt(c, mod)
        if sh % 16 != 0 or sh < 0 or sh > (48 if rd.x else 16):
            fail("shift must be 0, 16" .. (", 32 or 48" if rd.x else ""), c.ln)
    if v < 0 or v > 0xffff:
        fail("immediate out of range (0..65535)", c.ln)
    let opc = 3 if mn == "movk" else (2 if mn == "movz" else 0)
    return 0x12800000 | (opc << 29) | sfb(rd) | ((sh // 16) << 21) | (v << 5) | rd.n

# mov: register, stack pointer, or an immediate chosen as movz / movn / orr
func h_mov(c, ops):
    need(c, ops, 2)
    if ops[0].r == nil:
        fail("register expected", c.ln)
    let rd = ops[0].r
    if ops[1].r != nil:
        let rm = ops[1].r
        same_size(c, rd, rm)
        if rd.sp or rm.sp:
            if rd.zr or rm.zr:
                fail("the zero register is not allowed here", c.ln)
            return 0x11000000 | sfb(rd) | (rm.n << 5) | rd.n
        return 0x2A0003E0 | sfb(rd) | (rm.n << 16) | rd.n
    if not is_imm(ops[1]):
        fail("register or immediate expected", c.ln)
    let v0 = imm(c, ops[1])
    let v = v0
    let size = 64 if rd.x else 32
    if not rd.x:
        v = v & 0xffffffff
    let hws = size // 16
    for hw in range(hws):
        let part = (v >> (hw * 16)) & 0xffff
        let rest = v & ~(0xffff << (hw * 16))
        if rest == 0 and (hw != 3 or true):
            return 0x52800000 | sfb(rd) | (hw << 21) | (part << 5) | rd.n
    let nv = ~v
    if not rd.x:
        nv = nv & 0xffffffff
    for hw in range(hws):
        let part = (nv >> (hw * 16)) & 0xffff
        let rest = nv & ~(0xffff << (hw * 16))
        if rest == 0:
            return 0x12800000 | sfb(rd) | (hw << 21) | (part << 5) | rd.n
    let b = bitmask_enc(v0, rd.x)
    if b != nil:
        return 0x32000000 | sfb(rd) | (b[0] << 22) | (b[1] << 16) | (b[2] << 10) | (0x1f << 5) | rd.n
    fail("immediate cannot be materialised by a single mov: " .. to_string(imm(c, ops[1])), c.ln)

# ---- bitfield, shifts, extract ------------------------------------------------------------------------
func bfm(c, base, rd, rn, immr, imms):
    let w = 64 if rd.x else 32
    range_check(c, immr, 0, w - 1, "bit position")
    range_check(c, imms, 0, w - 1, "bit position")
    return base | sfb(rd) | ((1 << 22) if rd.x else 0) | (immr << 16) | (imms << 10) | (rn.n << 5) | rd.n

func h_shift(c, mn, ops):
    need(c, ops, 3)
    let rd = gpr(c, ops[0])
    let rn = gpr(c, ops[1])
    same_size(c, rd, rn)
    if ops[2].r != nil:
        same_size(c, rd, ops[2].r)
        let opc = {lsl: 0x2000, lsr: 0x2400, asr: 0x2800, ror: 0x2C00}[mn]
        return 0x1AC00000 | opc | sfb(rd) | (ops[2].r.n << 16) | (rn.n << 5) | rd.n
    let sh = imm(c, ops[2])
    let w = 64 if rd.x else 32
    range_check(c, sh, 0, w - 1, "shift amount")
    if mn == "lsl":
        return bfm(c, 0x53000000, rd, rn, (w - sh) % w, w - 1 - sh)
    if mn == "lsr":
        return bfm(c, 0x53000000, rd, rn, sh, w - 1)
    if mn == "asr":
        return bfm(c, 0x13000000, rd, rn, sh, w - 1)
    return 0x13800000 | sfb(rd) | ((1 << 22) if rd.x else 0) | (rn.n << 16) | (sh << 10) | (rn.n << 5) | rd.n

func h_bitfield(c, mn, ops):
    let w = 0
    if mn == "sxtb" or mn == "sxth" or mn == "sxtw" or mn == "uxtb" or mn == "uxth":
        need(c, ops, 2)
        let rd = gpr(c, ops[0])
        let rr = gpr(c, ops[1])
        if rr.x:
            fail("w source register expected", c.ln)
        if mn == "sxtw" and not rd.x:
            fail("x destination register expected", c.ln)
        if mn.starts_with("u") and rd.x:
            fail("w registers expected", c.ln)
        let hi = 7 if mn.ends_with("b") else (15 if mn.ends_with("h") else 31)
        return bfm(c, 0x13000000 if mn.starts_with("s") else 0x53000000, rd, rr, 0, hi)
    if mn == "bfc":
        need(c, ops, 3)
        let rd = gpr(c, ops[0])
        w = 64 if rd.x else 32
        let lsb = imm(c, ops[1])
        let wd = imm(c, ops[2])
        range_check(c, lsb, 0, w - 1, "lsb")
        range_check(c, wd, 1, w - lsb, "width")
        return bfm(c, 0x33000000, rd, zr_op(rd.x).r, (w - lsb) % w, wd - 1)
    need(c, ops, 4)
    let rd = gpr(c, ops[0])
    let rn = gpr(c, ops[1])
    same_size(c, rd, rn)
    w = 64 if rd.x else 32
    if mn == "sbfm" or mn == "ubfm" or mn == "bfm":
        let base = {sbfm: 0x13000000, bfm: 0x33000000, ubfm: 0x53000000}[mn]
        return bfm(c, base, rd, rn, imm(c, ops[2]), imm(c, ops[3]))
    let lsb = imm(c, ops[2])
    let wd = imm(c, ops[3])
    range_check(c, lsb, 0, w - 1, "lsb")
    range_check(c, wd, 1, w - lsb, "width")
    if mn == "ubfx":
        return bfm(c, 0x53000000, rd, rn, lsb, lsb + wd - 1)
    if mn == "sbfx":
        return bfm(c, 0x13000000, rd, rn, lsb, lsb + wd - 1)
    if mn == "bfxil":
        return bfm(c, 0x33000000, rd, rn, lsb, lsb + wd - 1)
    if mn == "ubfiz":
        return bfm(c, 0x53000000, rd, rn, (w - lsb) % w, wd - 1)
    if mn == "sbfiz":
        return bfm(c, 0x13000000, rd, rn, (w - lsb) % w, wd - 1)
    return bfm(c, 0x33000000, rd, rn, (w - lsb) % w, wd - 1)

func h_extr(c, ops):
    need(c, ops, 4)
    let rd = gpr(c, ops[0])
    let rn = gpr(c, ops[1])
    let rm = gpr(c, ops[2])
    same_size(c, rd, rn)
    same_size(c, rd, rm)
    let lsb = imm(c, ops[3])
    range_check(c, lsb, 0, 63 if rd.x else 31, "lsb")
    return 0x13800000 | sfb(rd) | ((1 << 22) if rd.x else 0) | (rm.n << 16) | (lsb << 10) | (rn.n << 5) | rd.n

# ---- multiply, divide, carry, conditional ----------------------------------------------------------------
func h_arith3(c, mn, ops):
    need(c, ops, 3)
    let rd = gpr(c, ops[0])
    let rn = gpr(c, ops[1])
    let rm = gpr(c, ops[2])
    same_size(c, rd, rn)
    same_size(c, rd, rm)
    let base = {udiv: 0x1AC00800, sdiv: 0x1AC00C00, adc: 0x1A000000, adcs: 0x3A000000, sbc: 0x5A000000, sbcs: 0x7A000000, mul: 0x1B007C00, mneg: 0x1B00FC00}[mn]
    return base | sfb(rd) | (rm.n << 16) | (rn.n << 5) | rd.n

func h_madd(c, mn, ops):
    need(c, ops, 4)
    let rd = gpr(c, ops[0])
    let rn = gpr(c, ops[1])
    let rm = gpr(c, ops[2])
    let ra = gpr(c, ops[3])
    same_size(c, rd, rn)
    same_size(c, rd, rm)
    same_size(c, rd, ra)
    let base = 0x1B008000 if mn == "msub" else 0x1B000000
    return base | sfb(rd) | (rm.n << 16) | (ra.n << 10) | (rn.n << 5) | rd.n

# smull / umull / smaddl / umaddl / smsubl / umsubl / smnegl / umnegl : x = w * w + x
func h_longmul(c, mn, ops):
    let rd = gpr(c, ops[0])
    let rn = gpr(c, ops[1])
    let rm = gpr(c, ops[2])
    if not rd.x or rn.x or rm.x:
        fail("x destination and w sources expected", c.ln)
    let ra = nil
    let o0 = 0
    let u = 0
    if mn.starts_with("u"):
        u = 1
    if mn == "smull" or mn == "umull" or mn == "smnegl" or mn == "umnegl":
        need(c, ops, 3)
        ra = {n: 31}
        if mn.ends_with("negl"):
            o0 = 1
    else:
        need(c, ops, 4)
        ra = gpr(c, ops[3])
        if not ra.x:
            fail("x accumulator expected", c.ln)
        o0 = 1 if mn.contains("sub") else 0
    return 0x9B200000 | (u << 23) | (rm.n << 16) | (o0 << 15) | (ra.n << 10) | (rn.n << 5) | rd.n

func h_mulh(c, mn, ops):
    need(c, ops, 3)
    let rd = gpr(c, ops[0])
    let rn = gpr(c, ops[1])
    let rm = gpr(c, ops[2])
    if not rd.x or not rn.x or not rm.x:
        fail("x registers expected", c.ln)
    return (0x9B407C00 if mn == "smulh" else 0x9BC07C00) | (rm.n << 16) | (rn.n << 5) | rd.n

func h_csel(c, mn, ops):
    need(c, ops, 4)
    let rd = gpr(c, ops[0])
    let rn = gpr(c, ops[1])
    let rm = gpr(c, ops[2])
    same_size(c, rd, rn)
    same_size(c, rd, rm)
    let base = {csel: 0x1A800000, csinc: 0x1A800400, csinv: 0x5A800000, csneg: 0x5A800400}[mn]
    return base | sfb(rd) | (rm.n << 16) | (cond_of(c, ops[3]) << 12) | (rn.n << 5) | rd.n

# cset / csetm / cinc / cinv / cneg
func h_cset(c, mn, ops):
    if mn == "cset" or mn == "csetm":
        need(c, ops, 2)
        let rd = gpr(c, ops[0])
        let cc = cond_of(c, ops[1])
        if cc >= 14:
            fail("al / nv are not allowed here", c.ln)
        let base = 0x1A9F07E0 if mn == "cset" else 0x5A9F03E0
        return base | sfb(rd) | (inv_cond(cc) << 12) | rd.n
    need(c, ops, 3)
    let rd = gpr(c, ops[0])
    let rn = gpr(c, ops[1])
    same_size(c, rd, rn)
    let cc = cond_of(c, ops[2])
    if cc >= 14:
        fail("al / nv are not allowed here", c.ln)
    let base = {cinc: 0x1A800400, cinv: 0x5A800000, cneg: 0x5A800400}[mn]
    return base | sfb(rd) | (rn.n << 16) | (inv_cond(cc) << 12) | (rn.n << 5) | rd.n

func h_ccmp(c, mn, ops):
    need(c, ops, 4)
    let rn = gpr(c, ops[0])
    let nzcv = imm(c, ops[2])
    range_check(c, nzcv, 0, 15, "nzcv")
    let cc = cond_of(c, ops[3])
    let base = 0x7A400000 if mn == "ccmp" else 0x3A400000
    if ops[1].r != nil:
        same_size(c, rn, ops[1].r)
        return base | sfb(rn) | (ops[1].r.n << 16) | (cc << 12) | (rn.n << 5) | nzcv
    let v = imm(c, ops[1])
    range_check(c, v, 0, 31, "immediate")
    return base | 0x800 | sfb(rn) | (v << 16) | (cc << 12) | (rn.n << 5) | nzcv

func h_unary(c, mn, ops):
    need(c, ops, 2)
    let rd = gpr(c, ops[0])
    let rn = gpr(c, ops[1])
    same_size(c, rd, rn)
    let base = 0
    if mn == "rbit":
        base = 0x5AC00000
    elif mn == "rev16":
        base = 0x5AC00400
    elif mn == "rev32":
        if not rd.x:
            fail("x registers expected", c.ln)
        base = 0x5AC00800
    elif mn == "rev":
        base = 0x5AC00C00 if rd.x else 0x5AC00800
    elif mn == "clz":
        base = 0x5AC01000
    else:
        base = 0x5AC01400
    return base | sfb(rd) | (rn.n << 5) | rd.n

# ---- pc-relative, branches ----------------------------------------------------------------------------
func h_adr(c, mn, ops):
    need(c, ops, 2)
    let rd = gpr(c, ops[0])
    let t = imm(c, ops[1])
    if mn == "adr":
        let d = t - c.pc
        range_check(c, d, -1048576, 1048575, "adr offset")
        return 0x10000000 | ((d & 3) << 29) | (((d >> 2) & 0x7ffff) << 5) | rd.n
    let d = (t >> 12) - (c.pc >> 12)
    range_check(c, d, -1048576, 1048575, "adrp page offset")
    return 0x90000000 | ((d & 3) << 29) | (((d >> 2) & 0x7ffff) << 5) | rd.n

func h_branch(c, mn, ops):
    need(c, ops, 1)
    return (0x14000000 if mn == "b" else 0x94000000) | branch_off(c, ops[0], 26)

func h_bcond(c, mn, ops):
    need(c, ops, 1)
    let cc = mn.slice(2)
    if not has(CONDS, cc):
        fail("unknown condition '" .. cc .. "'", c.ln)
    return 0x54000000 | (branch_off(c, ops[0], 19) << 5) | CONDS[cc]

func h_cbz(c, mn, ops):
    need(c, ops, 2)
    let rt = gpr(c, ops[0])
    return (0x34000000 if mn == "cbz" else 0x35000000) | sfb(rt) | (branch_off(c, ops[1], 19) << 5) | rt.n

func h_tbz(c, mn, ops):
    need(c, ops, 3)
    let rt = gpr(c, ops[0])
    let b = imm(c, ops[1])
    range_check(c, b, 0, 63 if rt.x else 31, "bit number")
    return (0x36000000 if mn == "tbz" else 0x37000000) | ((b >> 5) << 31) | ((b & 31) << 19) | (branch_off(c, ops[2], 14) << 5) | rt.n

func h_bri(c, mn, ops):
    if mn == "ret":
        need(c, ops, 0, 1)
        let n = 30
        if len(ops) == 1:
            n = gpr(c, ops[0]).n
        return 0xD65F0000 | (n << 5)
    need(c, ops, 1)
    let r = gpr(c, ops[0])
    if not r.x:
        fail("x register expected", c.ln)
    return (0xD61F0000 if mn == "br" else 0xD63F0000) | (r.n << 5)

# ---- system ---------------------------------------------------------------------------------------------
const BARRIER = {oshld: 1, oshst: 2, osh: 3, nshld: 5, nshst: 6, nsh: 7, ishld: 9, ishst: 10, ish: 11, ld: 13, st: 14, sy: 15}
const SYSREG = {nzcv: [3, 3, 4, 2, 0], fpcr: [3, 3, 4, 4, 0], fpsr: [3, 3, 4, 4, 1], tpidr_el0: [3, 3, 13, 0, 2], tpidrro_el0: [3, 3, 13, 0, 3],
                cntvct_el0: [3, 3, 14, 0, 2], cntfrq_el0: [3, 3, 14, 0, 0], cntpct_el0: [3, 3, 14, 0, 1], midr_el1: [3, 0, 0, 0, 0],
                mpidr_el1: [3, 0, 0, 0, 5], dczid_el0: [3, 3, 0, 0, 7], ctr_el0: [3, 3, 0, 0, 1], currentel: [3, 0, 4, 2, 2],
                daif: [3, 3, 4, 2, 1], sp_el0: [3, 0, 4, 1, 0], tpidr_el1: [3, 0, 13, 0, 4], id_aa64isar0_el1: [3, 0, 0, 6, 0],
                id_aa64pfr0_el1: [3, 0, 0, 4, 0], id_aa64mmfr0_el1: [3, 0, 0, 7, 0], id_aa64isar1_el1: [3, 0, 0, 6, 1]}

func sysreg_enc(c, o):
    let l = o.l
    let r = nil
    if has(SYSREG, l):
        r = SYSREG[l]
    elif l.starts_with("s") and l.contains("_c"):
        # s3_3_c4_c2_0
        let p = l.split("_")
        if len(p) != 5 or p[2].slice(0, 1) != "c" or p[3].slice(0, 1) != "c":
            fail("bad system register '" .. o.s .. "'", c.ln)
        r = [to_int(p[0].slice(1)), to_int(p[1]), to_int(p[2].slice(1)), to_int(p[3].slice(1)), to_int(p[4])]
    else:
        fail("unknown system register '" .. o.s .. "'", c.ln)
    return ((r[0] - 2) << 19) | (r[1] << 16) | (r[2] << 12) | (r[3] << 8) | (r[4] << 5)

func h_sys(c, mn, ops):
    if mn == "mrs":
        need(c, ops, 2)
        let rt = gpr(c, ops[0])
        return 0xD5300000 | sysreg_enc(c, ops[1]) | rt.n
    if mn == "msr":
        need(c, ops, 2)
        let rt = gpr(c, ops[1])
        return 0xD5100000 | sysreg_enc(c, ops[0]) | rt.n
    if mn == "svc" or mn == "hvc" or mn == "smc" or mn == "brk" or mn == "hlt":
        need(c, ops, 1)
        let v = imm(c, ops[0])
        range_check(c, v, 0, 0xffff, "immediate")
        let base = {svc: 0xD4000001, hvc: 0xD4000002, smc: 0xD4000003, brk: 0xD4200000, hlt: 0xD4400000}[mn]
        return base | (v << 5)
    # dmb / dsb / isb / clrex
    need(c, ops, 0, 1)
    let opt = 15
    if len(ops) == 1:
        if has(BARRIER, ops[0].l):
            opt = BARRIER[ops[0].l]
        else:
            opt = imm(c, ops[0])
            range_check(c, opt, 0, 15, "barrier option")
    let base = {dmb: 0xD50330BF, dsb: 0xD503309F, isb: 0xD50330DF, clrex: 0xD503305F}[mn]
    return base | (opt << 8)

const NOARG = {nop: 0xD503201F, yield: 0xD503203F, wfe: 0xD503205F, wfi: 0xD503207F, sev: 0xD503209F, sevl: 0xD50320BF, eret: 0xD69F03E0,
               drps: 0xD6BF03E0, csdb: 0xD503229F, esb: 0xD503221F, paciasp: 0xD503233F, autiasp: 0xD50323BF,
               pacibsp: 0xD503237F, autibsp: 0xD50323FF, bti: 0xD503241F, dgh: 0xD50320DF}

# ---- loads and stores --------------------------------------------------------------------------------------
# [size, opc, V, scale-shift] of the transfer register for ldr/str-like instructions; mn: base mnemonic without the u (ldur -> ldr)
func ldst_kind(c, mn, rt_op):
    let load = mn.starts_with("ld")
    let sfx = mn.slice(3)
    if rt_op.r != nil:
        let r = rt_op.r
        if mn == "ldrsw":
            if not r.x:
                fail("x register expected", c.ln)
            return [2, 2, 0]
        if mn == "ldrsb" or mn == "ldrsh":
            return [0 if mn == "ldrsb" else 1, 3 if not r.x else 2, 0]
        if mn == "ldrb" or mn == "strb":
            if r.x:
                fail("w register expected", c.ln)
            return [0, 1 if load else 0, 0]
        if mn == "ldrh" or mn == "strh":
            if r.x:
                fail("w register expected", c.ln)
            return [1, 1 if load else 0, 0]
        return [3 if r.x else 2, 1 if load else 0, 0]
    if rt_op.f != nil:
        if sfx != "":
            fail("this instruction takes a general register", c.ln)
        let b = rt_op.f.bits
        let opc = 1 if load else 0
        if b == 128:
            return [0, 3 if load else 2, 1]
        return [{8: 0, 16: 1, 32: 2, 64: 3}[b], opc, 1]
    fail("register expected, got '" .. rt_op.s .. "'", c.ln)

func rt_num(c, o):
    if o.r != nil:
        return o.r.n
    if o.f != nil:
        return o.f.n
    fail("register expected, got '" .. o.s .. "'", c.ln)

func ilog2(v):
    let n = 0
    while (1 << n) < v:
        n += 1
    return n

func h_ldst(c, mn0, ops):
    # unscaled forms: ldur / stur and the b / h / sb / sh / sw variants
    let mn = mn0
    let unscaled = false
    if mn0.starts_with("ldur") or mn0.starts_with("stur"):
        unscaled = true
        mn = mn0.slice(0, 2) .. "r" .. mn0.slice(4)
    need(c, ops, 2, 3)
    let k = ldst_kind(c, mn, ops[0])
    let size = k[0]
    let opc = k[1]
    let vb = k[2]
    let rn_size = 16 if (vb == 1 and opc >= 2) else (1 << size)
    let sc = ilog2(rn_size)
    let t = rt_num(c, ops[0])
    let m = ops[1].mem
    let top = (size << 30) | (opc << 22) | (vb << 26)
    if m == nil:
        # literal: ldr Rt, label
        if unscaled or mn.starts_with("st") or (mn != "ldr" and mn != "ldrsw"):
            fail("memory operand expected", c.ln)
        let off = branch_off(c, ops[1], 19)
        if ops[0].r != nil:
            let r = ops[0].r
            if mn == "ldrsw":
                return 0x98000000 | (off << 5) | t
            return (0x58000000 if r.x else 0x18000000) | (off << 5) | t
        return ({32: 0x1C000000, 64: 0x5C000000, 128: 0x9C000000}[ops[0].f.bits]) | (off << 5) | t
    let b = m.base.n
    if m.reg != nil:
        if len(ops) == 3:
            fail("bad addressing mode", c.ln)
        if unscaled:
            fail("register offset is not available for unscaled loads / stores", c.ln)
        let opt = 3
        let amt = 0
        let s = 0
        if m.mod != nil:
            let nm = m.mod.op
            if nm == "lsl":
                opt = 3
            elif nm == "uxtw" or nm == "sxtw" or nm == "sxtx" or nm == "uxtx":
                opt = EXTENDS[nm]
            else:
                fail("bad index modifier", c.ln)
            if m.mod.amt != nil:
                amt = eval_str(c, m.mod.amt)
                if amt != 0 and amt != sc:
                    fail("shift amount must be 0 or " .. to_string(sc), c.ln)
                s = 1 if sc == 0 or amt != 0 else 0
        if (opt == 3 or opt == 7) != m.reg.x:
            fail("index register has the wrong size", c.ln)
        return 0x38200800 | top | (m.reg.n << 16) | (opt << 13) | (s << 12) | (b << 5) | t
    let off = 0
    if m.imm != nil:
        off = eval_str(c, m.imm)
    if m.pre:
        range_check(c, off, -256, 255, "offset")
        return 0x38000C00 | top | ((off & 0x1ff) << 12) | (b << 5) | t
    if len(ops) == 3:
        let po = imm(c, ops[2])
        range_check(c, po, -256, 255, "offset")
        return 0x38000400 | top | ((po & 0x1ff) << 12) | (b << 5) | t
    if not unscaled and off >= 0 and off % (1 << sc) == 0 and (off >> sc) <= 4095:
        return 0x39000000 | top | ((off >> sc) << 10) | (b << 5) | t
    if off >= -256 and off <= 255:
        return 0x38000000 | top | ((off & 0x1ff) << 12) | (b << 5) | t
    fail("offset out of range or misaligned: " .. to_string(off), c.ln)

func h_pair(c, mn, ops):
    need(c, ops, 3, 4)
    let load = mn.starts_with("ld")
    let r1 = ops[0]
    let r2 = ops[1]
    let opc = 0
    let vb = 0
    let sc = 2
    if mn == "ldpsw":
        opc = 1
        sc = 2
        if r1.r == nil or not r1.r.x:
            fail("x registers expected", c.ln)
    elif r1.r != nil:
        if r2.r == nil or r1.r.x != r2.r.x:
            fail("register sizes differ", c.ln)
        opc = 2 if r1.r.x else 0
        sc = 3 if r1.r.x else 2
    elif r1.f != nil:
        if r2.f == nil or r1.f.bits != r2.f.bits:
            fail("register sizes differ", c.ln)
        vb = 1
        let b = r1.f.bits
        opc = {32: 0, 64: 1, 128: 2}[b]
        sc = {32: 2, 64: 3, 128: 4}[b]
    else:
        fail("register expected", c.ln)
    let m = ops[2].mem
    if m == nil:
        fail("memory operand expected", c.ln)
    let off = 0
    if m.imm != nil:
        off = eval_str(c, m.imm)
    let idx = 2
    if m.pre:
        idx = 3
    elif len(ops) == 4:
        idx = 1
        off = imm(c, ops[3])
    if off % (1 << sc) != 0:
        fail("offset must be a multiple of " .. to_string(1 << sc), c.ln)
    let o7 = off >> sc
    range_check(c, o7, -64, 63, "offset")
    let nt = 0
    if mn.ends_with("np"):
        nt = 1
        idx = 0
    return 0x28000000 | (opc << 30) | (vb << 26) | (idx << 23) | ((1 if load else 0) << 22) | ((o7 & 0x7f) << 15) | (r2.r.n if r2.r != nil else r2.f.n) << 10 | (m.base.n << 5) | rt_num(c, r1)

# ---- exclusive / acquire-release / atomics -------------------------------------------------------------------
const EXCL = {ldxr: 0x085F7C00, ldaxr: 0x085FFC00, ldar: 0x08DFFC00, stxr: 0x08007C00, stlxr: 0x0800FC00, stlr: 0x089FFC00,
              ldapr: 0x38BFC000}

func h_excl(c, mn, ops):
    let sz = 2
    let base = mn
    if mn.ends_with("b") and has(EXCL, mn.slice(0, len(mn) - 1)):
        sz = 0
        base = mn.slice(0, len(mn) - 1)
    elif mn.ends_with("h") and has(EXCL, mn.slice(0, len(mn) - 1)):
        sz = 1
        base = mn.slice(0, len(mn) - 1)
    let st = base == "stxr" or base == "stlxr"
    need(c, ops, 3 if st else 2)
    let k = 1 if st else 0
    let rt = gpr(c, ops[k])
    if sz == 2:
        sz = 3 if rt.x else 2
    elif rt.x:
        fail("w register expected", c.ln)
    let m = ops[k + 1].mem
    if m == nil or m.imm != nil and eval_str(c, m.imm) != 0 or m.reg != nil or m.pre:
        fail("[xn] expected", c.ln)
    let w = EXCL[base] | (sz << 30) | (m.base.n << 5) | rt.n
    if st:
        let rs = gpr(c, ops[0])
        if rs.x:
            fail("w status register expected", c.ln)
        w = w | (rs.n << 16)
    return w

func h_excl_pair(c, mn, ops):
    let st = mn == "stxp" or mn == "stlxp"
    need(c, ops, 4 if st else 3)
    let k = 1 if st else 0
    let r1 = gpr(c, ops[k])
    let r2 = gpr(c, ops[k + 1])
    same_size(c, r1, r2)
    let m = ops[k + 2].mem
    if m == nil:
        fail("[xn] expected", c.ln)
    let sz = 1 if r1.x else 0
    let base = {ldxp: 0x887F0000, ldaxp: 0x887F8000, stxp: 0x88200000, stlxp: 0x88208000}[mn]
    let w = base | (sz << 30) | (r2.n << 10) | (m.base.n << 5) | r1.n
    if st:
        w = w | (gpr(c, ops[0]).n << 16)
    return w

const LSE_OPS = {ldadd: 0, ldclr: 1, ldeor: 2, ldset: 3, ldsmax: 4, ldsmin: 5, ldumax: 6, ldumin: 7, swp: 8}
# [base, acquire, release, size or -1 (by register)]
func parse_atomic(mn):
    let s = mn
    let size = -1
    let stform = false
    if s.starts_with("st") and has(LSE_OPS, "ld" .. s.slice(2).replace("l", "")) and false:
        pass
    let sfx_size = -1
    # size suffix
    let cands = [s]
    if s.ends_with("b") or s.ends_with("h"):
        cands.append(s.slice(0, len(s) - 1))
    for cand in cands:
        let a = 0
        let r = 0
        let name = cand
        for sfx in ["al", "a", "l"]:
            if name.ends_with(sfx):
                let nm = name.slice(0, len(name) - len(sfx))
                if has(LSE_OPS, nm) or nm == "cas":
                    a = 1 if sfx != "l" else 0
                    r = 1 if sfx != "a" else 0
                    name = nm
                    break
        if has(LSE_OPS, name) or name == "cas":
            let sz = -1
            if cand != s:
                sz = 0 if s.ends_with("b") else 1
            return [name, a, r, sz, false]
    # store forms: stadd stclr ... (acquire never)
    if s.starts_with("st") and len(s) > 3:
        let rest = s.slice(2)
        let cs = [rest]
        if rest.ends_with("b") or rest.ends_with("h"):
            cs.append(rest.slice(0, len(rest) - 1))
        for cand in cs:
            let r = 0
            let name = cand
            if name.ends_with("l") and has(LSE_OPS, "ld" .. name.slice(0, len(name) - 1)):
                name = name.slice(0, len(name) - 1)
                r = 1
            if has(LSE_OPS, "ld" .. name) and name != "":
                let sz = -1
                if cand != rest:
                    sz = 0 if rest.ends_with("b") else 1
                return ["ld" .. name, 0, r, sz, true]
    return nil

func h_atomic(c, mn, ops, pa):
    let name = pa[0]
    let a = pa[1]
    let r = pa[2]
    let size = pa[3]
    let stf = pa[4]
    if name == "cas":
        need(c, ops, 3)
        let rs = gpr(c, ops[0])
        let rt = gpr(c, ops[1])
        let m = ops[2].mem
        if m == nil:
            fail("[xn] expected", c.ln)
        let sz = size if size >= 0 else (3 if rt.x else 2)
        return 0x08A07C00 | (sz << 30) | (a << 22) | (rs.n << 16) | (r << 15) | (m.base.n << 5) | rt.n
    let rs = gpr(c, ops[0])
    let rt = nil
    let mi = 1
    if stf:
        need(c, ops, 2)
        rt = {n: 31, x: rs.x}
    else:
        need(c, ops, 3)
        rt = gpr(c, ops[1])
        mi = 2
        same_size(c, rs, rt)
    let m = ops[mi].mem
    if m == nil:
        fail("[xn] expected", c.ln)
    let sz = size if size >= 0 else (3 if rs.x else 2)
    let opc = LSE_OPS[name]
    let w = 0x38200000 | (sz << 30) | (a << 23) | (r << 22) | (rs.n << 16) | (m.base.n << 5) | rt.n
    if name == "swp":
        w = w | 0x8000
    else:
        w = w | (opc << 12)
    return w

const PRFOP = {pldl1keep: 0, pldl1strm: 1, pldl2keep: 2, pldl2strm: 3, pldl3keep: 4, pldl3strm: 5, plil1keep: 8, plil1strm: 9, plil2keep: 10,
               plil2strm: 11, plil3keep: 12, plil3strm: 13, pstl1keep: 16, pstl1strm: 17, pstl2keep: 18, pstl2strm: 19, pstl3keep: 20, pstl3strm: 21}

func h_prfm(c, mn, ops):
    need(c, ops, 2)
    let op = 0
    if has(PRFOP, ops[0].l):
        op = PRFOP[ops[0].l]
    else:
        op = imm(c, ops[0])
    range_check(c, op, 0, 31, "prefetch operation")
    let m = ops[1].mem
    if m == nil:
        let off = branch_off(c, ops[1], 19)
        return 0xD8000000 | (off << 5) | op
    if m.reg != nil:
        let opt = 3
        let s = 0
        if m.mod != nil:
            opt = 3 if m.mod.op == "lsl" else EXTENDS[m.mod.op]
            if m.mod.amt != nil:
                s = 1 if eval_str(c, m.mod.amt) == 3 else 0
        return 0xF8A00800 | (m.reg.n << 16) | (opt << 13) | (s << 12) | (m.base.n << 5) | op
    let off = 0 if m.imm == nil else eval_str(c, m.imm)
    if mn == "prfm" and off >= 0 and off % 8 == 0 and off // 8 <= 4095:
        return 0xF9800000 | ((off // 8) << 10) | (m.base.n << 5) | op
    if mn == "prfm":
        fail("offset out of range or misaligned: " .. to_string(off), c.ln)
    range_check(c, off, -256, 255, "offset")
    return 0xF8800000 | ((off & 0x1ff) << 12) | (m.base.n << 5) | op

# ---- scalar floating point -----------------------------------------------------------------------------------
func fp_type(c, f):
    if f == nil:
        fail("floating-point register expected", c.ln)
    if f.bits == 32:
        return 0
    if f.bits == 64:
        return 1
    if f.bits == 16:
        return 3
    fail("s, d or h register expected", c.ln)

func fpr(c, o):
    if o.f == nil:
        fail("floating-point register expected, got '" .. o.s .. "'", c.ln)
    return o.f

const FP2 = {fadd: 0x1E202800, fsub: 0x1E203800, fmul: 0x1E200800, fdiv: 0x1E201800, fmax: 0x1E204800, fmin: 0x1E205800,
             fmaxnm: 0x1E206800, fminnm: 0x1E207800, fnmul: 0x1E208800}
const FP1 = {fabs: 0x1E20C000, fneg: 0x1E214000, fsqrt: 0x1E21C000, frintn: 0x1E244000, frintp: 0x1E24C000, frintm: 0x1E254000,
             frintz: 0x1E25C000, frinta: 0x1E264000, frintx: 0x1E274000, frinti: 0x1E27C000}
const FPCVT = {fcvtns: 0x1E200000, fcvtnu: 0x1E210000, scvtf: 0x1E220000, ucvtf: 0x1E230000, fcvtas: 0x1E240000, fcvtau: 0x1E250000,
               fcvtps: 0x1E280000, fcvtpu: 0x1E290000, fcvtms: 0x1E300000, fcvtmu: 0x1E310000, fcvtzs: 0x1E380000, fcvtzu: 0x1E390000}

func h_fp2(c, mn, ops):
    need(c, ops, 3)
    let d = fpr(c, ops[0])
    let n = fpr(c, ops[1])
    let m = fpr(c, ops[2])
    if d.bits != n.bits or d.bits != m.bits:
        fail("register sizes differ", c.ln)
    return FP2[mn] | (fp_type(c, d) << 22) | (m.n << 16) | (n.n << 5) | d.n

func h_fp1(c, mn, ops):
    need(c, ops, 2)
    let d = fpr(c, ops[0])
    let n = fpr(c, ops[1])
    if d.bits != n.bits:
        fail("register sizes differ", c.ln)
    return FP1[mn] | (fp_type(c, d) << 22) | (n.n << 5) | d.n

func h_fcvt(c, ops):
    need(c, ops, 2)
    let d = fpr(c, ops[0])
    let n = fpr(c, ops[1])
    if d.bits == n.bits:
        fail("fcvt needs two different sizes", c.ln)
    return 0x1E224000 | (fp_type(c, n) << 22) | (fp_type(c, d) << 15) | (n.n << 5) | d.n

# fcvtzs Xd, Dn / scvtf Dd, Xn  (and the fixed-point forms with #fbits)
func h_fpint(c, mn, ops):
    need(c, ops, 2, 3)
    let base = FPCVT[mn]
    let tofp = mn == "scvtf" or mn == "ucvtf"
    if tofp:
        let d = fpr(c, ops[0])
        let n = gpr(c, ops[1])
        if len(ops) == 3:
            let fb = imm(c, ops[2])
            range_check(c, fb, 1, 64 if n.x else 32, "fractional bits")
            return (0x1E020000 | (0x10000 if mn == "ucvtf" else 0)) | sfb(n) | (fp_type(c, d) << 22) | ((64 - fb) << 10) | (n.n << 5) | d.n
        return base | sfb(n) | (fp_type(c, d) << 22) | (n.n << 5) | d.n
    let d = gpr(c, ops[0])
    let n = fpr(c, ops[1])
    if len(ops) == 3:
        let fb = imm(c, ops[2])
        range_check(c, fb, 1, 64 if d.x else 32, "fractional bits")
        return (0x1E188000 if mn == "fcvtzs" else 0x1E198000) | sfb(d) | (fp_type(c, n) << 22) | ((64 - fb) << 10) | (n.n << 5) | d.n
    return base | sfb(d) | (fp_type(c, n) << 22) | (n.n << 5) | d.n

func h_fmov(c, ops):
    need(c, ops, 2)
    let a = ops[0]
    let b = ops[1]
    if a.f != nil and b.f != nil:
        if a.f.bits != b.f.bits:
            fail("register sizes differ", c.ln)
        return 0x1E204000 | (fp_type(c, a.f) << 22) | (b.f.n << 5) | a.f.n
    if a.f != nil and b.r != nil:
        let t = fp_type(c, a.f)
        if (a.f.bits == 64) != b.r.x and a.f.bits != 16:
            fail("register sizes differ", c.ln)
        if a.f.bits == 16:
            return 0x1EE70000 | (0x80000000 if b.r.x else 0) | (b.r.n << 5) | a.f.n
        return (0x1E270000 if not b.r.x else 0x9E670000) | (b.r.n << 5) | a.f.n
    if a.r != nil and b.f != nil:
        if a.f == nil and (b.f.bits == 64) != a.r.x and b.f.bits != 16:
            fail("register sizes differ", c.ln)
        if b.f.bits == 16:
            return 0x1EE60000 | (0x80000000 if a.r.x else 0) | (b.f.n << 5) | a.r.n
        return (0x1E260000 if not a.r.x else 0x9E660000) | (b.f.n << 5) | a.r.n
    if a.f != nil and is_imm(b):
        let t = fp_type(c, a.f)
        let v = nil
        let s = b.s
        if s.starts_with("#"):
            s = s.slice(1)
        v = to_float(trim(s))
        if v == 0.0 and not s.starts_with("-"):
            return ({32: 0x1E270000, 64: 0x9E670000, 16: 0x1EE70000}[a.f.bits]) | (31 << 5) | a.f.n
        let i8 = fp_imm8(v)
        if i8 == nil:
            fail("floating-point immediate cannot be encoded: " .. b.s, c.ln)
        return 0x1E201000 | (t << 22) | (i8 << 13) | a.f.n
    if a.v != nil and b.r != nil and a.v.lane == 1 and a.v.esz == 64:
        return 0x9EAF0000 | (b.r.n << 5) | a.v.n
    if a.r != nil and b.v != nil and b.v.lane == 1 and b.v.esz == 64:
        return 0x9EAE0000 | (b.v.n << 5) | a.r.n
    fail("unsupported fmov operands", c.ln)

func h_fcmp(c, mn, ops):
    need(c, ops, 2)
    let n = fpr(c, ops[0])
    let e = 0x10 if mn == "fcmpe" else 0
    if ops[1].f != nil:
        if ops[1].f.bits != n.bits:
            fail("register sizes differ", c.ln)
        return 0x1E202000 | (fp_type(c, n) << 22) | (ops[1].f.n << 16) | (n.n << 5) | e
    let z = ops[1].s
    if z.starts_with("#"):
        z = z.slice(1)
    if to_float(trim(z)) != 0.0:
        fail("only #0.0 can be compared with", c.ln)
    return 0x1E202008 | (fp_type(c, n) << 22) | (n.n << 5) | e

func h_fccmp(c, mn, ops):
    need(c, ops, 4)
    let n = fpr(c, ops[0])
    let m = fpr(c, ops[1])
    let nzcv = imm(c, ops[2])
    range_check(c, nzcv, 0, 15, "nzcv")
    return (0x1E200400 | (0x10 if mn == "fccmpe" else 0)) | (fp_type(c, n) << 22) | (m.n << 16) | (cond_of(c, ops[3]) << 12) | (n.n << 5) | nzcv

func h_fcsel(c, ops):
    need(c, ops, 4)
    let d = fpr(c, ops[0])
    let n = fpr(c, ops[1])
    let m = fpr(c, ops[2])
    return 0x1E200C00 | (fp_type(c, d) << 22) | (m.n << 16) | (cond_of(c, ops[3]) << 12) | (n.n << 5) | d.n

func h_fmadd(c, mn, ops):
    need(c, ops, 4)
    let d = fpr(c, ops[0])
    let n = fpr(c, ops[1])
    let m = fpr(c, ops[2])
    let a = fpr(c, ops[3])
    let base = {fmadd: 0x1F000000, fmsub: 0x1F008000, fnmadd: 0x1F200000, fnmsub: 0x1F208000}[mn]
    return base | (fp_type(c, d) << 22) | (m.n << 16) | (a.n << 10) | (n.n << 5) | d.n

# ---- Advanced SIMD (filled in below) -------------------------------------------------------------------------
const VEC_OPS = {}
func h_vec(c, mn, ops):
    fail("unsupported instruction '" .. mn .. "'", c.ln)

# ---- dispatch ---------------------------------------------------------------------------------------------
func with_zr(ops, x):
    let out = [zr_op(x)]
    for o in ops:
        out.append(o)
    return out

func encode(c, mn, ops):
    if mn == "add" or mn == "adds" or mn == "sub" or mn == "subs":
        return h_addsub(c, mn, ops)
    if mn == "cmp" or mn == "cmn":
        need(c, ops, 2, 3)
        if ops[0].r == nil:
            fail("register expected", c.ln)
        let r = ops[0].r
        return h_addsub(c, "subs" if mn == "cmp" else "adds", with_zr(ops, r.x))
    if mn == "neg" or mn == "negs":
        need(c, ops, 2, 3)
        let r = gpr(c, ops[0])
        let o2 = [ops[0], zr_op(r.x)]
        for k in range(1, len(ops)):
            o2.append(ops[k])
        return h_addsub(c, "sub" if mn == "neg" else "subs", o2)
    if has(LOGIC, mn):
        return h_logic(c, mn, ops)
    if mn == "tst":
        need(c, ops, 2, 3)
        let r = gpr(c, ops[0])
        return h_logic(c, "ands", with_zr(ops, r.x))
    if mn == "mvn":
        need(c, ops, 2, 3)
        let r = gpr(c, ops[0])
        let o2 = [ops[0], zr_op(r.x)]
        for k in range(1, len(ops)):
            o2.append(ops[k])
        return h_logic(c, "orn", o2)
    if mn == "mov":
        return h_mov(c, ops)
    if mn == "movz" or mn == "movn" or mn == "movk":
        return h_movwide(c, mn, ops)
    if mn == "lsl" or mn == "lsr" or mn == "asr" or mn == "ror":
        return h_shift(c, mn, ops)
    if mn == "sbfm" or mn == "ubfm" or mn == "bfm" or mn == "ubfx" or mn == "sbfx" or mn == "bfxil" or mn == "ubfiz" or mn == "sbfiz" or mn == "bfi" or mn == "bfc":
        return h_bitfield(c, mn, ops)
    if mn == "sxtb" or mn == "sxth" or mn == "sxtw" or mn == "uxtb" or mn == "uxth":
        return h_bitfield(c, mn, ops)
    if mn == "extr":
        return h_extr(c, ops)
    if mn == "udiv" or mn == "sdiv" or mn == "adc" or mn == "adcs" or mn == "sbc" or mn == "sbcs" or mn == "mul" or mn == "mneg":
        return h_arith3(c, mn, ops)
    if mn == "ngc" or mn == "ngcs":
        need(c, ops, 2)
        let r = gpr(c, ops[0])
        return h_arith3(c, "sbc" if mn == "ngc" else "sbcs", [ops[0], zr_op(r.x), ops[1]])
    if mn == "madd" or mn == "msub":
        return h_madd(c, mn, ops)
    if mn == "smull" or mn == "umull" or mn == "smaddl" or mn == "umaddl" or mn == "smsubl" or mn == "umsubl" or mn == "smnegl" or mn == "umnegl":
        return h_longmul(c, mn, ops)
    if mn == "smulh" or mn == "umulh":
        return h_mulh(c, mn, ops)
    if mn == "csel" or mn == "csinc" or mn == "csinv" or mn == "csneg":
        return h_csel(c, mn, ops)
    if mn == "cset" or mn == "csetm" or mn == "cinc" or mn == "cinv" or mn == "cneg":
        return h_cset(c, mn, ops)
    if mn == "ccmp" or mn == "ccmn":
        return h_ccmp(c, mn, ops)
    if mn == "rbit" or mn == "rev" or mn == "rev16" or mn == "rev32" or mn == "clz" or mn == "cls":
        return h_unary(c, mn, ops)
    if mn == "adr" or mn == "adrp":
        return h_adr(c, mn, ops)
    if mn == "b" or mn == "bl":
        return h_branch(c, mn, ops)
    if mn.starts_with("b.") and len(mn) > 2:
        return h_bcond(c, mn, ops)
    if mn == "cbz" or mn == "cbnz":
        return h_cbz(c, mn, ops)
    if mn == "tbz" or mn == "tbnz":
        return h_tbz(c, mn, ops)
    if mn == "br" or mn == "blr" or mn == "ret":
        return h_bri(c, mn, ops)
    if has(NOARG, mn):
        need(c, ops, 0)
        return NOARG[mn]
    if mn == "mrs" or mn == "msr" or mn == "svc" or mn == "hvc" or mn == "smc" or mn == "brk" or mn == "hlt" or mn == "dmb" or mn == "dsb" or mn == "isb" or mn == "clrex":
        return h_sys(c, mn, ops)
    if mn == "ldr" or mn == "str" or mn == "ldrb" or mn == "strb" or mn == "ldrh" or mn == "strh" or mn == "ldrsb" or mn == "ldrsh" or mn == "ldrsw":
        return h_ldst(c, mn, ops)
    if mn == "ldur" or mn == "stur" or mn == "ldurb" or mn == "sturb" or mn == "ldurh" or mn == "sturh" or mn == "ldursb" or mn == "ldursh" or mn == "ldursw":
        return h_ldst(c, mn, ops)
    if mn == "ldp" or mn == "stp" or mn == "ldpsw" or mn == "ldnp" or mn == "stnp":
        return h_pair(c, mn, ops)
    if mn == "prfm" or mn == "prfum":
        return h_prfm(c, mn, ops)
    if mn == "ldxp" or mn == "ldaxp" or mn == "stxp" or mn == "stlxp":
        return h_excl_pair(c, mn, ops)
    let base1 = mn
    if mn.ends_with("b") or mn.ends_with("h"):
        base1 = mn.slice(0, len(mn) - 1)
    if has(EXCL, mn) or has(EXCL, base1):
        return h_excl(c, mn, ops)
    if has(FP2, mn):
        return h_fp2(c, mn, ops)
    if has(FP1, mn):
        return h_fp1(c, mn, ops)
    if mn == "fcvt":
        return h_fcvt(c, ops)
    if has(FPCVT, mn):
        return h_fpint(c, mn, ops)
    if mn == "fmov":
        return h_fmov(c, ops)
    if mn == "fcmp" or mn == "fcmpe":
        return h_fcmp(c, mn, ops)
    if mn == "fccmp" or mn == "fccmpe":
        return h_fccmp(c, mn, ops)
    if mn == "fcsel":
        return h_fcsel(c, ops)
    if mn == "fmadd" or mn == "fmsub" or mn == "fnmadd" or mn == "fnmsub":
        return h_fmadd(c, mn, ops)
    let pa = parse_atomic(mn)
    if pa != nil:
        return h_atomic(c, mn, ops, pa)
    if has(VEC_OPS, mn) or mn == "mov" or mn == "dup" or mn == "ins" or mn == "movi":
        return h_vec(c, mn, ops)
    fail("unknown instruction '" .. mn .. "'", c.ln)

# ---- assembler driver ------------------------------------------------------------------------------------
func strip_comment(line):
    let n = len(line)
    let i = 0
    let inq = 0
    while i < n:
        let ch = line[i]
        if inq != 0:
            if ch == 92:
                i += 1
            elif ch == inq:
                inq = 0
        elif ch == 34 or ch == 39:
            # a quote right after "#" is not possible; treat as string start
            inq = ch
        elif ch == 59 or ch == 64:
            return line.slice(0, i)
        elif ch == 47 and i + 1 < n and line[i + 1] == 47:
            return line.slice(0, i)
        i += 1
    return line

# the statements of a source: {ln, label names, mnemonic, operand text}
func parse_source(src):
    let stmts = []
    let lines = src.split("\n")
    let in_c = false
    for li in range(len(lines)):
        let line = lines[li]
        let ln = li + 1
        # /* ... */ comments
        if in_c:
            let e = line.find("*/", 0)
            if e < 0:
                continue
            line = line.slice(e + 2)
            in_c = false
        let b = line.find("/*", 0)
        while b >= 0:
            let e = line.find("*/", b + 2)
            if e < 0:
                line = line.slice(0, b)
                in_c = true
                break
            line = line.slice(0, b) .. " " .. line.slice(e + 2)
            b = line.find("/*", 0)
        line = trim(strip_comment(line))
        # ';' separated statements are not supported; labels first
        let labels = []
        while true:
            let j = 0
            while j < len(line) and is_idchar(line[j]):
                j += 1
            if j > 0 and j < len(line) and line[j] == 58 and (j + 1 >= len(line) or line[j + 1] != 58):
                labels.append(line.slice(0, j))
                line = trim(line.slice(j + 1))
            else:
                break
        if len(line) == 0:
            if len(labels) > 0:
                stmts.append({ln: ln, labels: labels, mn: "", rest: ""})
            continue
        let sp = 0
        while sp < len(line) and line[sp] != 32 and line[sp] != 9:
            sp += 1
        let mn = line.slice(0, sp).lower()
        let rest = trim(line.slice(sp))
        # name = expr
        if rest.starts_with("=") and not mn.contains("."):
            stmts.append({ln: ln, labels: labels, mn: ".set", rest: line.slice(0, sp) .. "," .. trim(rest.slice(1))})
            continue
        stmts.append({ln: ln, labels: labels, mn: mn, rest: rest})
    return stmts

func unescape(c, s):
    let out = []
    let i = 0
    while i < len(s):
        let ch = s[i]
        if ch == 92 and i + 1 < len(s):
            let e = s[i + 1]
            i += 2
            if e == 110:
                out.append(10)
            elif e == 116:
                out.append(9)
            elif e == 114:
                out.append(13)
            elif e == 48:
                out.append(0)
            elif e == 120 and i + 1 < len(s):
                out.append(digit_val(s[i]) * 16 + digit_val(s[i + 1]))
                i += 2
            else:
                out.append(e)
        else:
            out.append(ch)
            i += 1
    return out

func str_arg(c, s):
    s = trim(s)
    if len(s) < 2 or s[0] != 34 or s[len(s) - 1] != 34:
        fail("string expected", c.ln)
    return unescape(c, s.slice(1, len(s) - 1))

func put_le(out, v, n):
    for i in range(n):
        out.append((v >> (8 * i)) & 0xff)

const DATA_DIRS = {".byte": 1, ".1byte": 1, ".hword": 2, ".short": 2, ".2byte": 2, ".word": 4, ".long": 4, ".int": 4, ".4byte": 4, ".quad": 8,
                   ".xword": 8, ".dword": 8, ".8byte": 8}
const IGNORED = [".text", ".data", ".bss", ".section", ".global", ".globl", ".type", ".size", ".arch", ".cpu", ".file", ".ident", ".weak",
                 ".hidden", ".local", ".comm", ".req", ".ltorg", ".pool", ".cfi_startproc", ".cfi_endproc", ".align_text", ".private_extern"]

# the bytes a directive contributes (pass2: with values), or its size in pass 1
func directive_bytes(c, mn, rest):
    if has(DATA_DIRS, mn):
        let n = DATA_DIRS[mn]
        let out = []
        for a in split_ops(rest):
            put_le(out, eval_str(c, a) if c.pass2 else 0, n)
        return out
    if mn == ".ascii" or mn == ".asciz" or mn == ".string":
        let out = []
        for a in split_ops(rest):
            for b in str_arg(c, a):
                out.append(b)
            if mn != ".ascii":
                out.append(0)
        return out
    if mn == ".space" or mn == ".skip" or mn == ".zero" or mn == ".fill":
        let parts = split_ops(rest)
        let n = eval_str(c, parts[0])
        let fill = 0
        if mn != ".zero" and len(parts) > 1:
            fill = eval_str(c, parts[1]) & 0xff
        if n < 0 or n > 1048576 * 64:
            fail("bad size", c.ln)
        let out = []
        for i in range(n):
            out.append(fill)
        return out
    if mn == ".align" or mn == ".balign" or mn == ".p2align":
        let parts = split_ops(rest)
        let a = eval_str(c, parts[0])
        let al = a if mn == ".balign" else (1 << a)
        if al <= 0 or al > 65536:
            fail("bad alignment", c.ln)
        let pad = (al - (c.pc % al)) % al
        let fill = 0
        if len(parts) > 1 and len(trim(parts[1])) > 0:
            fill = eval_str(c, parts[1]) & 0xff
        let out = []
        for i in range(pad):
            out.append(fill)
        return out
    return nil

func asm_run(src, opts):
    let c = {pc: 0, base: 0, ln: 0, syms: {}, nlab: {}, pass2: false, si: 0, out: []}
    if has(opts, "base"):
        c.base = opts.base
    if has(opts, "defines"):
        for k, v in opts.defines:
            c.syms[k] = v
    let stmts = parse_source(src)
    # pass 1: addresses of the labels
    c.pc = c.base
    for si in range(len(stmts)):
        let st = stmts[si]
        c.ln = st.ln
        c.si = si
        for lb in st.labels:
            if all_digits(lb):
                if not has(c.nlab, lb):
                    c.nlab[lb] = []
                c.nlab[lb].append([si, c.pc])
            else:
                if has(c.syms, lb):
                    fail("symbol '" .. lb .. "' is already defined", st.ln)
                c.syms[lb] = c.pc
        let mn = st.mn
        if mn == "":
            continue
        if mn == ".equ" or mn == ".set":
            let p = split_ops(st.rest)
            if len(p) != 2:
                fail(mn .. " name, value expected", st.ln)
            c.syms[trim(p[0])] = eval_str(c, p[1])
        elif IGNORED.contains(mn):
            pass
        elif mn == ".org":
            let t = eval_str(c, st.rest)
            if t < c.pc:
                fail(".org moves backwards", st.ln)
            c.pc = t
        else:
            let b = directive_bytes(c, mn, st.rest) if mn.starts_with(".") else nil
            if b != nil:
                c.pc += len(b)
            elif mn.starts_with("."):
                fail("unknown directive '" .. mn .. "'", st.ln)
            else:
                c.pc += 4
    # pass 2: encode
    c.pass2 = true
    c.pc = c.base
    for si in range(len(stmts)):
        let st = stmts[si]
        c.ln = st.ln
        c.si = si
        let mn = st.mn
        if mn == "" or mn == ".equ" or mn == ".set" or IGNORED.contains(mn):
            continue
        if mn == ".org":
            let t = eval_str(c, st.rest)
            while c.pc < t:
                c.out.append(0)
                c.pc += 1
            continue
        if mn.starts_with("."):
            let b = directive_bytes(c, mn, st.rest)
            for x in b:
                c.out.append(x)
            c.pc += len(b)
            continue
        let ops = []
        for o in split_ops(st.rest):
            if len(o) == 0:
                fail("empty operand", st.ln)
            ops.append(parse_operand(o, st.ln))
        let w = encode(c, mn, ops)
        put_le(c.out, w & 0xffffffff, 4)
        c.pc += 4
    return c

# assemble(source, {base: 0, defines: {NAME: value}}) -> {bytes, symbols, size, base}
export func assemble(src, opts = {}):
    let c = asm_run(src, opts)
    let syms = {}
    for k, v in c.syms:
        syms[k] = v
    return {bytes: c.out, symbols: syms, size: len(c.out), base: c.base}

# assembler source -> a callable C-ABI function (AArch64 hosts; needs --allow-ffi and --allow-asm)
export func function(src, decl):
    if ffi.abi() != "aarch64":
        throw error("RuntimeError", "asm_a64.function needs an AArch64 host; assemble for the target and pass the bytes to ffi.asm")
    return ffi.asm(assemble(src, {}).bytes, decl)

