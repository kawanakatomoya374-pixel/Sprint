# lpcc: LPCC, the Low Power C Compiler. A C89 / C99 (subset) compiler written in Sprint, built the way TCC is: one pass, no syntax tree, code is
# generated while the parser reads. x86-64 machine code is emitted directly (no assembler) into a static Linux ELF; the libc subset is compiled lazily, only for what the program uses.
#
#   import lpcc
#   let r = lpcc.compile(source, "prog.c")
#   fs.write_bytes("prog", r.elf)           # chmod +x, then run
#   r.code_size, r.front_ms, r.link_ms       # statistics
#
# Supported: char short int long (long long = long) with signed / unsigned, float and double (long double = double), pointers, arrays (also variable length
# ones in a function), struct / union (also by value as argument and result, System V classification, anonymous members, bit-fields), enum, typedef, function
# pointers, variadic functions (System V va_list), all statements, all operators, ?: , casts, sizeof, compound literals, designated initializers, string and
# character literals, initializer lists, global data, the preprocessor (#define with and without parameters, # and ##, __LINE__, __FILE__, #undef, #if / #ifdef /
# #elif / #else / #endif, #include "file" through opts.read; <...> headers are the built-in ones).
# Output: a static Linux executable (opts.obj = false; with a small built-in libc) or a relocatable ELF object (opts.obj = true) that gcc / ld can link.
# Not supported: complex numbers, long double precision, multi-dimensional VLAs, goto / continue out of a block that declares a VLA (the stack is reclaimed at the block end).
# A small C library (stdio / string / stdlib subset) is built in: it is compiled together with the program, the system is reached through raw syscalls.
import str
import time
import typed
import lpcclex

let toks = []
let tp = 0
let code = []
let labpos = []
let fixl = []
let fixs = []
let syms = {}
let dbytes = []
let sbytes = []
let dfix = []
let gotos = {}
let lbl = 0
let scopes = []
let tags = {}
let frame = 0
let cur_fn = nil
let brk_l = []
let cnt_l = []
let case_l = []
let nstr = 0
let cx_mode = false
let TYPE_WORDS = ["void", "char", "short", "int", "long", "signed", "unsigned", "struct", "union", "enum", "const", "volatile", "static", "extern", "typedef", "register", "auto", "inline", "restrict", "_Bool", "float", "double", "_Static_assert", "_Noreturn", "_Thread_local", "_Alignas", "_Atomic"]
let TYPE_SET = {}
for w in TYPE_WORDS:
    TYPE_SET[w] = 1

func fail(msg, line = 0):
    throw error("LpccError", ("line " .. to_string(line) .. ": " if line > 0 else "") .. msg)

# ===================================================================== lexer
func is_digit(c):
    return c >= 48 and c <= 57
func is_alpha(c):
    return (c >= 97 and c <= 122) or (c >= 65 and c <= 90) or c == 95
func is_alnum(c):
    return is_alpha(c) or is_digit(c)
func is_hex(c):
    return is_digit(c) or (c >= 97 and c <= 102) or (c >= 65 and c <= 70)
func hex_val(c):
    if is_digit(c):
        return c - 48
    if c >= 97:
        return c - 87
    return c - 55

const PUNCT3 = ["<<=", ">>=", "..."]
const PUNCT2 = ["->", "++", "--", "<<", ">>", "<=", ">=", "==", "!=", "&&", "||", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "##"]

func tok(k, v, line, bol, sp):
    return {k: k, v: v, l: line, bol: bol, sp: sp}

# one escape sequence of a string or character literal; i is the index after the backslash; returns [value, next index]
func lex_escape(cs, i, line):
    let c = cs[i]
    if c == 110:
        return [10, i + 1]
    if c == 116:
        return [9, i + 1]
    if c == 114:
        return [13, i + 1]
    if c == 48 or (c >= 49 and c <= 55):
        let v = 0
        let n = 0
        while i < len(cs) and n < 3 and cs[i] >= 48 and cs[i] <= 55:
            v = v * 8 + (cs[i] - 48)
            i += 1
            n += 1
        return [v & 255, i]
    if c == 120:
        let v = 0
        i += 1
        while i < len(cs) and is_hex(cs[i]):
            v = v * 16 + hex_val(cs[i])
            i += 1
        return [v & 255, i]
    if c == 97:
        return [7, i + 1]
    if c == 98:
        return [8, i + 1]
    if c == 102:
        return [12, i + 1]
    if c == 118:
        return [11, i + 1]
    if c == 101:
        return [27, i + 1]
    return [c, i + 1]

# character classes by byte: 1 identifier start, 2 digit, 4 hex digit, 8 white space (not newline)
let ID_SP = {}
let ID_NSP = {}
let P_SP = {}
let P_NSP = {}
let CL = []
for i in range(256):
    let f = 0
    if (i >= 97 and i <= 122) or (i >= 65 and i <= 90) or i == 95:
        f |= 1
    if i >= 48 and i <= 57:
        f |= 2
    if (i >= 48 and i <= 57) or (i >= 97 and i <= 102) or (i >= 65 and i <= 70):
        f |= 4
    if i == 32 or i == 9 or i == 13 or i == 12 or i == 11:
        f |= 8
    CL.append(f)

# the second bytes that make a two character punctuator, by first byte
let PUNCT2_SET = []
for i in range(256):
    PUNCT2_SET.append(nil)
for p2 in PUNCT2:
    let b0 = str.to_bytes(p2)
    if PUNCT2_SET[b0[0]] == nil:
        PUNCT2_SET[b0[0]] = []
    PUNCT2_SET[b0[0]].append(b0[1])

# the rest of a decimal constant that no longer fits 63 bits: computed in two 32 bit halves, wrapping like an unsigned 64 bit value
func dec_wrap(v, cs, i):
    let hi = v >> 32
    let lo = v & 4294967295
    while (CL[cs[i]] & 2) != 0:
        let l2 = lo * 10 + (cs[i] - 48)
        lo = l2 & 4294967295
        hi = (hi * 10 + (l2 >> 32)) & 4294967295
        i += 1
    if hi >= 2147483648:
        hi -= 4294967296
    return [(hi << 32) | lo, i]

# the lexer is native (lpcc/c/lpcclex.c); this Sprint version is the reference it is tested against
export func lex_sp(src):
    let cs = str.to_bytes(src)
    let n = len(cs)
    cs.append(0)
    cs.append(0)
    cs.append(0)
    let out = []
    let i = 0
    let line = 1
    let bol = true
    let sp = false
    while i < n:
        let c = cs[i]
        let cl = CL[c]
        if (cl & 8) != 0:
            sp = true
            i += 1
            continue
        if c == 10:
            line += 1
            bol = true
            sp = false
            i += 1
            continue
        if (cl & 1) != 0:
            let s = i
            i += 1
            while (CL[cs[i]] & 3) != 0:
                i += 1
            let nm = src.slice(s, i)
            if bol:
                out.append({k: "id", v: nm, l: line, bol: true, sp: sp})
            else:
                # tokens that do not start a line are shared (no line number: error messages look back to the start of the line)
                let tab = ID_SP if sp else ID_NSP
                if has(tab, nm):
                    out.append(tab[nm])
                else:
                    let nt = {k: "id", v: nm, bol: false, sp: sp}
                    tab[nm] = nt
                    out.append(nt)
        elif (cl & 2) != 0 or (c == 46 and (CL[cs[i + 1]] & 2) != 0):
            let v = 0
            let un = false
            let lg = false
            let ns = i
            let isf = false
            if c == 48 and (cs[i + 1] == 120 or cs[i + 1] == 88):
                i += 2
                while (CL[cs[i]] & 4) != 0:
                    v = v * 16 + hex_val(cs[i])
                    i += 1
            elif c == 48:
                while (CL[cs[i]] & 2) != 0:
                    v = v * 8 + (cs[i] - 48)
                    i += 1
            else:
                while (CL[cs[i]] & 2) != 0:
                    if v > 900000000000000000:
                        let w = dec_wrap(v, cs, i)
                        v = w[0]
                        i = w[1]
                        break
                    v = v * 10 + (cs[i] - 48)
                    i += 1
            if c != 48 or (cs[ns + 1] != 120 and cs[ns + 1] != 88):
                if cs[i] == 46 or cs[i] == 101 or cs[i] == 69:
                    # a floating constant: digits [. digits] [e [+-] digits] [f|l]
                    let ip = src.slice(ns, i)
                    if cs[i] == 46:
                        i += 1
                    let fs = i
                    while (CL[cs[i]] & 2) != 0:
                        i += 1
                    let fp = src.slice(fs, i)
                    let ex = ""
                    if cs[i] == 101 or cs[i] == 69:
                        let es = i + 1
                        i += 1
                        if cs[i] == 43 or cs[i] == 45:
                            i += 1
                        while (CL[cs[i]] & 2) != 0:
                            i += 1
                        ex = "e" .. src.slice(es, i)
                    let fv = to_float((ip if ip != "" else "0") .. "." .. (fp if fp != "" else "0") .. ex)
                    let f32 = false
                    if cs[i] == 102 or cs[i] == 70:
                        f32 = true
                        i += 1
                    elif cs[i] == 108 or cs[i] == 76:
                        i += 1
                    out.append({k: "flt", v: fv, f: f32, l: line, bol: bol, sp: sp})
                    isf = true
            if isf:
                bol = false
                sp = false
                continue
            while cs[i] == 117 or cs[i] == 85 or cs[i] == 108 or cs[i] == 76:
                if cs[i] == 117 or cs[i] == 85:
                    un = true
                else:
                    lg = true
                i += 1
            out.append({k: "num", v: v, l: line, bol: bol, sp: sp, un: un, lg: lg or v > 2147483647})
        elif c == 92 and cs[i + 1] == 10:         # a backslash before a newline joins the lines
            line += 1
            i += 2
            continue
        elif c == 47 and cs[i + 1] == 42:
            i += 2
            while i < n and not (cs[i] == 42 and cs[i + 1] == 47):
                if cs[i] == 10:
                    line += 1
                i += 1
            i += 2
            sp = true
            continue
        elif c == 47 and cs[i + 1] == 47:
            while i < n and cs[i] != 10:
                i += 1
            continue
        elif c == 34:
            let bytes = []
            i += 1
            while i < n and cs[i] != 34:
                if cs[i] == 92:
                    let e = lex_escape(cs, i + 1, line)
                    bytes.append(e[0])
                    i = e[1]
                else:
                    bytes.append(cs[i])
                    i += 1
            i += 1
            out.append({k: "str", v: bytes, l: line, bol: bol, sp: sp})
        elif c == 39:
            i += 1
            let v = 0
            if cs[i] == 92:
                let e = lex_escape(cs, i + 1, line)
                v = e[0]
                i = e[1]
            else:
                v = cs[i]
                i += 1
            if i >= n or cs[i] != 39:
                fail("unterminated character constant", line)
            i += 1
            out.append({k: "num", v: v, l: line, bol: bol, sp: sp, un: false, lg: false})
        else:
            let p = nil
            let c1 = cs[i + 1]
            let c2 = cs[i + 2]
            if (c == 60 and c1 == 60 and c2 == 61) or (c == 62 and c1 == 62 and c2 == 61) or (c == 46 and c1 == 46 and c2 == 46):
                p = src.slice(i, i + 3)
            elif c1 != 0 and PUNCT2_SET[c] != nil and PUNCT2_SET[c].contains(c1):
                p = src.slice(i, i + 2)
            else:
                p = src.slice(i, i + 1)
            i += len(p)
            if bol:
                out.append({k: "p", v: p, l: line, bol: true, sp: sp})
            else:
                let tab = P_SP if sp else P_NSP
                if has(tab, p):
                    out.append(tab[p])
                else:
                    let nt = {k: "p", v: p, bol: false, sp: sp}
                    tab[p] = nt
                    out.append(nt)
        bol = false
        sp = false
    out.append(tok("eof", "", line, true, false))
    return out

export func lex(src):
    return lpcclex.lex(src)

func utf8_bytes(c):
    if c < 128:
        return [c]
    if c < 2048:
        return [192 | (c >> 6), 128 | (c & 63)]
    if c < 65536:
        return [224 | (c >> 12), 128 | ((c >> 6) & 63), 128 | (c & 63)]
    return [240 | (c >> 18), 128 | ((c >> 12) & 63), 128 | ((c >> 6) & 63), 128 | (c & 63)]

# ===================================================================== preprocessor
let macros = {}
func is_macro(n):
    return has(macros, n) and macros[n] != nil
func cps(a):
    let r = ""
    for c in a:
        r = r .. str.from_codepoint(c)
    return r
let pp_headers = {}
let lsyms = {}
let cbase = 0
let cchunks = []
let cstarts = []
let vla_last = 0
let asm_fn = nil
let lit_start = 0
let lit_end = -1
let lit_val = 0
let lit_ty = nil
let sop_lit = false
let sop_val = 0
let sop_start = 0
let last_lea_start = 0
let last_lea_end = -1
let last_lea_off = 0
let cur_file = ""
let inc_read = nil
let inc_dirs = [""]
let inc_depth = 0

func line_of(toks, i):
    # the tokens of the directive that starts at toks[i] ('#'): up to the next token that begins a line
    let j = i + 1
    while j < len(toks) and not toks[j].bol:
        j += 1
    return j

func tok_text(t):
    if t.k == "str":
        let r = "\""
        for c in t.v:
            if c == 34 or c == 92:
                r = r .. "\\"
            r = r .. str.from_codepoint(c)
        return r .. "\""
    if t.k == "num" or t.k == "flt":
        return to_string(t.v)
    return t.v

# #param: the tokens of an argument as one string literal
func stringify(arg, line):
    let s = ""
    let k = 0
    while k < len(arg):
        if k > 0 and arg[k].sp:
            s = s .. " "
        s = s .. tok_text(arg[k])
        k += 1
    return tok("str", str.to_bytes(s), line, false, false)

# the tokens of parameter h (the variable arguments for h == len(params)), unexpanded
func arg_tokens(m, args, h, line):
    let np = len(m.params)
    if h < np:
        return args[h] if h < len(args) else []
    let r = []
    let k = np
    while k < len(args):
        if k > np:
            r.append(tok("p", ",", line, false, false))
        for a in args[k]:
            r.append(a)
        k += 1
    return r

func param_index(m, name):
    if m.params == nil:
        return -1
    let h = m.params.index_of(name)
    if h < 0 and m.va and name == "__VA_ARGS__":
        return len(m.params)
    return h

func is_pp(t, v):
    return t.k == "p" and t.v == v

# the replacement list of a macro with # and ## applied and the parameters replaced (arguments are expanded unless they are operands of # or ##)
func subst(m, args, t, hide):
    let body = []
    let mb = m.body
    let n = len(mb)
    let k = 0
    while k < n:
        let b = mb[k]
        if m.params != nil and is_pp(b, "#") and k + 1 < n and mb[k + 1].k == "id" and param_index(m, mb[k + 1].v) >= 0:
            body.append(stringify(arg_tokens(m, args, param_index(m, mb[k + 1].v), t.l), t.l))
            k += 2
            continue
        if is_pp(b, "##") and len(body) > 0 and k + 1 < n:
            let r = mb[k + 1]
            let h = param_index(m, r.v) if r.k == "id" else -1
            let rt = arg_tokens(m, args, h, t.l) if h >= 0 else [copy_tok(r, t)]
            let left = body.pop()
            if len(rt) == 0:
                if not (is_pp(left, ",") and h == len(m.params)):
                    body.append(left)
                k += 2
                continue
            if is_pp(left, ",") and h == len(m.params):
                body.append(left)
                for x in rt:
                    body.append(x)
                k += 2
                continue
            let pasted = lex(tok_text(left) .. tok_text(rt[0]))
            for q in range(len(pasted) - 1):
                body.append(copy_tok(pasted[q], t))
            for q in range(1, len(rt)):
                body.append(rt[q])
            k += 2
            continue
        let h = param_index(m, b.v) if b.k == "id" else -1
        if h >= 0:
            let raw = arg_tokens(m, args, h, t.l)
            if k + 1 < n and is_pp(mb[k + 1], "##"):
                if len(raw) == 0:
                    k += 2
                    continue
                for x in raw:
                    body.append(x)
            else:
                for x in expand(raw, hide):
                    body.append(x)
        else:
            body.append(copy_tok(b, t))
        k += 1
    return body

# expand the macros in a token list; hide holds the names that are being expanded (so that a macro does not expand itself)
func expand(toks, hide):
    let out = []
    let i = 0
    while i < len(toks):
        let t = toks[i]
        if t.k == "id" and is_macro(t.v) and not hide.contains(t.v):
            let m = macros[t.v]
            let tt = {l: t.l if has(t, "l") else line_at(toks, i), sp: t.sp}
            if m.params == nil:
                if m.special == 1:
                    out.append({k: "num", v: tt.l, l: tt.l, bol: false, sp: t.sp, un: false, lg: false})
                    i += 1
                    continue
                if m.special == 2:
                    out.append({k: "str", v: str.to_bytes(cur_file), l: tt.l, bol: false, sp: t.sp})
                    i += 1
                    continue
                for e in expand(subst(m, [], tt, hide), hide + [t.v]):
                    out.append(e)
                i += 1
                continue
            # a function-like macro needs a '(' after its name
            if i + 1 < len(toks) and toks[i + 1].k == "p" and toks[i + 1].v == "(":
                let j = i + 2
                let depth = 1
                let args = [[]]
                while j < len(toks) and depth > 0:
                    let a = toks[j]
                    if a.k == "p" and a.v == "(":
                        depth += 1
                    elif a.k == "p" and a.v == ")":
                        depth -= 1
                        if depth == 0:
                            break
                    if a.k == "p" and a.v == "," and depth == 1:
                        args.append([])
                    else:
                        args[len(args) - 1].append(a)
                    j += 1
                if len(m.params) == 0 and len(args) == 1 and len(args[0]) == 0:
                    args = []
                if len(args) < len(m.params) or (len(args) > len(m.params) and not m.va):
                    fail("macro " .. t.v .. " got the wrong number of arguments", tt.l)
                for e in expand(subst(m, args, tt, hide), hide + [t.v]):
                    out.append(e)
                i = j + 1
                continue
        out.append(t)
        i += 1
    return out

func copy_tok(b, at):
    let t = tok(b.k, b.v, at.l, false, b.sp)
    if b.k == "num":
        t.un = b.un
        t.lg = b.lg
    return t

# value of a #if expression: integers, defined(X), ! ~ - + * / % << >> < > <= >= == != & ^ | && || ?:
let pp_toks = []
let pp_pos = 0
func pp_peek():
    return pp_toks[pp_pos] if pp_pos < len(pp_toks) else tok("eof", "", 0, false, false)
func pp_next():
    let t = pp_peek()
    pp_pos += 1
    return t
func pp_is(v):
    let t = pp_peek()
    return t.k == "p" and t.v == v

func c_div(a, b):
    if b == 0:
        fail("division by zero in a constant")
    let q = abs_i(a) // abs_i(b)
    return q if (a < 0) == (b < 0) else -q
func c_mod(a, b):
    return a - c_div(a, b) * b
func abs_i(a):
    return -a if a < 0 else a

func pp_primary():
    if cx_mode:
        return cx_primary()
    let t = pp_next()
    if t.k == "num":
        return t.v
    if t.k == "p" and t.v == "(":
        let v = pp_cond()
        if pp_is(")"):
            pp_pos += 1
        return v
    if t.k == "p" and t.v == "!":
        return 1 if pp_primary() == 0 else 0
    if t.k == "p" and t.v == "-":
        return -pp_primary()
    if t.k == "p" and t.v == "+":
        return pp_primary()
    if t.k == "p" and t.v == "~":
        return -pp_primary() - 1
    return 0           # an unknown identifier is 0

const PP_LEVELS = [["||"], ["&&"], ["|"], ["^"], ["&"], ["==", "!="], ["<", ">", "<=", ">="], ["<<", ">>"], ["+", "-"], ["*", "/", "%"]]

func pp_bin(level):
    if level >= len(PP_LEVELS):
        return pp_primary()
    let l = pp_bin(level + 1)
    while pp_peek().k == "p" and PP_LEVELS[level].contains(pp_peek().v):
        let op = pp_next().v
        let r = pp_bin(level + 1)
        if op == "||":
            l = 1 if (l != 0 or r != 0) else 0
        elif op == "&&":
            l = 1 if (l != 0 and r != 0) else 0
        elif op == "|":
            l = l | r
        elif op == "^":
            l = l ^ r
        elif op == "&":
            l = l & r
        elif op == "==":
            l = 1 if l == r else 0
        elif op == "!=":
            l = 1 if l != r else 0
        elif op == "<":
            l = 1 if l < r else 0
        elif op == ">":
            l = 1 if l > r else 0
        elif op == "<=":
            l = 1 if l <= r else 0
        elif op == ">=":
            l = 1 if l >= r else 0
        elif op == "<<":
            l = l << r
        elif op == ">>":
            l = l >> r
        elif op == "+":
            l = cx_add(l, r, 1)
        elif op == "-":
            l = cx_add(l, r, -1)
        elif op == "*":
            l = l * r
        elif op == "/":
            l = c_div(l, r)
        else:
            l = c_mod(l, r)
    return l

func cx_add(l, r, sg):
    if type(l) == "table":
        return {lbl: l.lbl, off: l.off + sg * cx_num(r)}
    if type(r) == "table":
        if sg < 0:
            fail("not a constant expression")
        return {lbl: r.lbl, off: r.off + l}
    return l + sg * r

func pp_cond():
    let c = pp_bin(0)
    if pp_is("?"):
        pp_pos += 1
        let a = pp_cond()
        if pp_is(":"):
            pp_pos += 1
        let b = pp_cond()
        return a if c != 0 else b
    return c

func pp_eval(toks, line):
    # defined X / defined(X) first, then the macros, then evaluate
    let pre = []
    let i = 0
    while i < len(toks):
        let t = toks[i]
        if t.k == "id" and t.v == "defined":
            let name = nil
            if i + 1 < len(toks) and toks[i + 1].k == "p" and toks[i + 1].v == "(":
                name = toks[i + 2].v if i + 2 < len(toks) else ""
                i += 4
            else:
                name = toks[i + 1].v if i + 1 < len(toks) else ""
                i += 2
            let r = tok("num", 1 if is_macro(name) else 0, line, false, false)
            r.un = false
            r.lg = false
            pre.append(r)
            continue
        pre.append(t)
        i += 1
    pp_toks = expand(pre, [])
    pp_pos = 0
    return pp_cond()

export func preprocess(toks):
    let out = []
    let i = 0
    # conditional stack: each entry [taken_already, active_now, parent_active]
    let stack = []
    let active = true
    while i < len(toks):
        let t = toks[i]
        if t.k == "eof":
            break
        if t.bol and t.k == "p" and t.v == "#":
            let j = line_of(toks, i)
            let d = toks.slice(i + 1, j)
            let name = d[0].v if len(d) > 0 else ""
            let rest = d.slice(1, len(d)) if len(d) > 0 else []
            if name == "if" or name == "ifdef" or name == "ifndef":
                let v = false
                if active:
                    if name == "if":
                        v = pp_eval(rest, t.l) != 0
                    elif name == "ifdef":
                        v = len(rest) > 0 and is_macro(rest[0].v)
                    else:
                        v = len(rest) > 0 and not is_macro(rest[0].v)
                stack.append([v, active and v, active])
                active = active and v
            elif name == "elif":
                if len(stack) == 0:
                    fail("#elif without #if", t.l)
                let top = stack[len(stack) - 1]
                if top[0] or not top[2]:
                    active = false
                else:
                    let v = pp_eval(rest, t.l) != 0
                    top[0] = v
                    active = v
            elif name == "else":
                if len(stack) == 0:
                    fail("#else without #if", t.l)
                let top = stack[len(stack) - 1]
                active = top[2] and not top[0]
                top[0] = true
            elif name == "endif":
                if len(stack) == 0:
                    fail("#endif without #if", t.l)
                let top = stack.pop()
                active = top[2]
            elif active:
                if name == "define":
                    if len(rest) == 0:
                        fail("#define needs a name", t.l)
                    let nm = rest[0].v
                    let m = {params: nil, body: [], va: false, special: 0}
                    let k = 1
                    if len(rest) > 1 and rest[1].k == "p" and rest[1].v == "(" and not rest[1].sp:
                        m.params = []
                        k = 2
                        while k < len(rest) and not (rest[k].k == "p" and rest[k].v == ")"):
                            if rest[k].k == "id":
                                m.params.append(rest[k].v)
                            elif rest[k].k == "p" and rest[k].v == "...":
                                m.va = true
                            k += 1
                        k += 1
                    m.body = rest.slice(k, len(rest))
                    macros[nm] = m
                elif name == "undef":
                    if len(rest) > 0:
                        macros[rest[0].v] = nil
                elif name == "include":
                    # <...> headers are the built-in ones; "file" is read through opts.read (the command line gives it the file system)
                    if len(rest) > 0 and rest[0].k == "str" and inc_read != nil:
                        if inc_depth > 40:
                            fail("#include nested too deeply", t.l)
                        let path = str.from_bytes(rest[0].v)
                        let text = nil
                        for dir in inc_dirs:
                            if text == nil:
                                text = inc_read(path if dir == "" else dir .. "/" .. path)
                        if text == nil:
                            fail("cannot open #include \"" .. path .. "\"", t.l)
                        let it = lex(text)
                        let ne = toks.slice(0, j)
                        let q = 0
                        while q < len(it) - 1:
                            ne.append(it[q])
                            q += 1
                        let tail = toks.slice(j, len(toks))
                        for x in tail:
                            ne.append(x)
                        toks = ne
                        inc_depth += 1
                        i = j
                        continue
                elif name == "error":
                    fail("#error", t.l)
                elif name == "pragma" or name == "line" or name == "":
                    pass
                else:
                    fail("unknown directive #" .. name, t.l)
            i = j
            continue
        if active:
            out.append(t)
        i += 1
    if len(stack) > 0:
        fail("unterminated #if")
    let res = expand(out, [])
    res.append(tok("eof", "", 0, true, false))
    return res

# ===================================================================== types
func mk(k, sz, un):
    return {k: k, c: 1, sz: sz, un: un, al: sz}
const T_VOID = {k: "void", c: 0, sz: 1, un: false, al: 1}
const T_CHAR = {k: "char", c: 1, sz: 1, un: false, al: 1}
const T_UCHAR = {k: "char", c: 1, sz: 1, un: true, al: 1}
const T_SHORT = {k: "short", c: 1, sz: 2, un: false, al: 2}
const T_USHORT = {k: "short", c: 1, sz: 2, un: true, al: 2}
const T_INT = {k: "int", c: 1, sz: 4, un: false, al: 4}
const T_UINT = {k: "int", c: 1, sz: 4, un: true, al: 4}
const T_LONG = {k: "long", c: 1, sz: 8, un: false, al: 8}
const T_ULONG = {k: "long", c: 1, sz: 8, un: true, al: 8}
const T_FLOAT = {k: "float", c: 2, sz: 4, un: false, al: 4}
const T_DOUBLE = {k: "double", c: 2, sz: 8, un: false, al: 8}
func is_flt(t):
    return t.c == 2

func ptr(t):
    return {k: "ptr", c: 0, sz: 8, un: true, al: 8, b: t}
func arr(t, n):
    return {k: "arr", c: 0, sz: (t.sz * n if n >= 0 else 0), al: t.al, b: t, n: n, un: false}
func is_int(t):
    return t.c == 1
func is_scalar(t):
    return (t.c == 1) or (t.c == 2) or t.k == "ptr"
func promote(t):
    return T_INT if (t.c == 1) and t.sz < 4 else t
func arith(a, b):
    a = promote(a)
    b = promote(b)
    if a.sz > b.sz:
        return a
    if b.sz > a.sz:
        return b
    return a if a.un else b
func align_up(n, a):
    return (n + a - 1) // a * a

# ===================================================================== compiler state

# the line of toks[i]: tokens that start a line (or were made by a macro) know it, the others take the one before
func line_at(list_, i):
    if i >= len(list_):
        i = len(list_) - 1
    while i > 0 and not has(list_[i], "l"):
        i -= 1
    return list_[i].l if has(list_[i], "l") else 0

func err(msg):
    fail(msg, line_at(toks, tp))

func peek():
    return toks[tp]
func peek2():
    return toks[tp + 1] if tp + 1 < len(toks) else toks[len(toks) - 1]
func is_p(v):
    let t = toks[tp]
    return t.k == "p" and t.v == v
func is_id(v):
    let t = toks[tp]
    return t.k == "id" and t.v == v
func accept(v):
    if is_p(v):
        tp += 1
        return true
    return false
func expect(v):
    if not accept(v):
        err("expected '" .. v .. "' but found '" .. to_string(toks[tp].v) .. "'")
func ident():
    let t = toks[tp]
    if t.k != "id":
        err("expected a name")
    tp += 1
    return t.v

func so(o):
    return ("+" .. to_string(o)) if o >= 0 else to_string(o)

# ----- scopes
func push_scope():
    scopes.append({})
func pop_scope():
    scopes.pop()
func declare(name, ent):
    scopes[len(scopes) - 1][name] = ent
func find(name):
    let i = len(scopes) - 1
    while i >= 0:
        if has(scopes[i], name):
            return scopes[i][name]
        i -= 1
    return nil

# ===================================================================== constant expressions (also #if, with the same operator table)

func is_type_start():
    let t = toks[tp]
    if t.k != "id":
        return false
    if (t.v in TYPE_SET):
        return true
    let s = find(t.v)
    return s != nil and s.kind == "typedef"

func cx_primary():
    let t = pp_next()
    if t.k == "num":
        return t.v
    if t.k == "str":
        let l = new_str(t.v)
        return {lbl: l, off: 0}
    if t.k == "p" and t.v == "(":
        pp_sync_out()
        if is_type_start():
            let ty = type_name()
            expect(")")
            pp_sync_in()
            return cx_primary_cast(ty)
        pp_sync_in()
        let v = pp_cond()
        if pp_is(")"):
            pp_pos += 1
        return v
    if t.k == "p" and t.v == "!":
        return 1 if cx_num(cx_primary()) == 0 else 0
    if t.k == "p" and t.v == "-":
        return -cx_num(cx_primary())
    if t.k == "p" and t.v == "+":
        return cx_primary()
    if t.k == "p" and t.v == "~":
        return -cx_num(cx_primary()) - 1
    if t.k == "p" and t.v == "&":
        let n = pp_next()
        let s = find(n.v)
        if s == nil or s.kind == "local":
            fail("not a constant address", line_at(toks, tp))
        return {lbl: s.label, off: 0}
    if t.k == "id" and t.v == "sizeof":
        pp_sync_out()
        let ty = nil
        if is_p("(") and (tp + 1 < len(toks)) and type_start_at(tp + 1):
            tp += 1
            ty = type_name()
            expect(")")
        else:
            ty = expr_type_unary()
        pp_sync_in()
        return ty.sz
    if t.k == "id":
        let s = find(t.v)
        if s == nil:
            fail("'" .. t.v .. "' is not a constant", line_at(toks, tp))
        if s.kind == "const":
            return s.val
        if s.kind == "global" or s.kind == "func":
            return {lbl: s.label, off: 0}
        fail("'" .. t.v .. "' is not a constant", line_at(toks, tp))
    fail("not a constant expression", line_at(toks, tp))

func cx_primary_cast(ty):
    let v = cx_unary_after()
    if type(v) == "table":
        return v
    # truncate to the size of the type
    if (ty.c == 1) and ty.sz < 8:
        let m = (1 << (ty.sz * 8))
        v = v % m
        if not ty.un and v >= m // 2:
            v -= m
    return v

func cx_unary_after():
    return cx_primary()

func cx_num(v):
    if type(v) == "table":
        fail("not an integer constant")
    return v

func pp_sync_in():
    pp_toks = toks
    pp_pos = tp
func pp_sync_out():
    tp = pp_pos

func const_expr():
    # a constant expression read from the program's tokens
    pp_sync_in()
    cx_mode = true
    let v = pp_cond()
    cx_mode = false
    pp_sync_out()
    return v

func const_int():
    return cx_num(const_expr())

func skip_parens():
    expect("(")
    let d = 1
    while d > 0:
        if toks[tp].k == "eof":
            err("missing ')'")
        if is_p("("):
            d += 1
        elif is_p(")"):
            d -= 1
        tp += 1

# _Static_assert(constant, "message");
func static_assert():
    tp += 1
    expect("(")
    let v = const_int()
    let msg = "static assertion failed"
    if accept(","):
        msg = msg .. ": " .. asm_str_text()
    expect(")")
    expect(";")
    if v == 0:
        err(msg)

func asm_str_text():
    return asm_string()

# does the type a match the type b (for _Generic)?
func ty_same(a, b):
    if a.k != b.k or a.un != b.un:
        return false
    if a.k == "ptr" or a.k == "arr":
        return ty_same(a.b, b.b)
    if a.k == "struct" or a.k == "union":
        return a == b
    return true

# skip one association expression of _Generic: up to a ',' or ')' outside parentheses
func skip_assoc():
    let d = 0
    while true:
        if toks[tp].k == "eof":
            err("unterminated _Generic")
        if d == 0 and (is_p(",") or is_p(")")):
            return nil
        if is_p("(") or is_p("[") or is_p("{"):
            d += 1
        elif is_p(")") or is_p("]") or is_p("}"):
            d -= 1
        tp += 1

func generic_select():
    tp += 1
    expect("(")
    let mark = [len(code), len(fixl), len(fixs)]
    let cv = assign()
    snapshot_restore(mark)
    let ct = cv.ty
    if ct.k == "arr":
        ct = ptr(ct.b)
    expect(",")
    let chosen = -1
    let dflt = -1
    while true:
        let isd = false
        let ok = false
        if is_id("default"):
            tp += 1
            isd = true
        else:
            let ty = type_name()
            ok = ty_same(ct, ty)
        expect(":")
        if isd:
            dflt = tp
        elif ok and chosen < 0:
            chosen = tp
        skip_assoc()
        if not accept(","):
            break
    let endp = tp
    if chosen < 0:
        chosen = dflt
    if chosen < 0:
        err("_Generic: no association matches")
    tp = chosen
    let v = assign()
    tp = endp
    expect(")")
    return v

func type_start_at(i):
    let t = toks[i]
    if t.k != "id":
        return false
    if (t.v in TYPE_SET):
        return true
    let s = find(t.v)
    return s != nil and s.kind == "typedef"

# the type of a unary expression, without generating code (sizeof expr)
func expr_type_unary():
    let mark = [len(code), len(fixl), len(fixs)]
    let v = unary()
    snapshot_restore(mark)
    return v.ty

# throw away the code generated since mark (an expression that is only looked at for its type)
func snapshot_restore(mark):
    while len(code) > mark[0]:
        code.pop()
    while len(fixl) > mark[1]:
        fixl.pop()
    while len(fixs) > mark[2]:
        fixs.pop()

# ===================================================================== declarations
func new_str(bytes):
    nstr += 1
    let l = "Ls" .. to_string(nstr)
    syms[l] = ["s", len(sbytes)]
    for b in bytes:
        sbytes.append(b)
    sbytes.append(0)
    return l

func goto_label(name):
    if not has(gotos, name):
        gotos[name] = nl()
    return gotos[name]

# declspec: returns [type, storage]; storage is "", "static", "extern" or "typedef"
func declspec():
    let storage = ""
    let sign = 0          # 1 signed, 2 unsigned
    let size = ""         # "short", "long", "longlong"
    let base = nil
    let seen = false
    while true:
        let t = toks[tp]
        if t.k != "id":
            break
        let v = t.v
        if v == "static" or v == "extern" or v == "typedef":
            storage = v
            tp += 1
        elif v == "const" or v == "volatile" or v == "register" or v == "auto" or v == "inline" or v == "restrict" or v == "_Noreturn" or v == "_Thread_local" or v == "_Atomic":
            tp += 1
        elif v == "_Alignas":
            # accepted, but alignment stays natural (the stack and data are 16-byte aligned anyway)
            tp += 1
            skip_parens()
        elif v == "signed":
            sign = 1
            seen = true
            tp += 1
        elif v == "unsigned":
            sign = 2
            seen = true
            tp += 1
        elif v == "short":
            size = "short"
            seen = true
            tp += 1
        elif v == "long":
            size = "long" if size == "" else "longlong"
            seen = true
            tp += 1
        elif v == "void":
            base = T_VOID
            seen = true
            tp += 1
        elif v == "char":
            base = T_CHAR
            seen = true
            tp += 1
        elif v == "int":
            base = T_INT
            seen = true
            tp += 1
        elif v == "_Bool":
            base = T_UCHAR
            seen = true
            tp += 1
        elif v == "float":
            base = T_FLOAT
            seen = true
            tp += 1
        elif v == "double":
            base = T_DOUBLE
            seen = true
            tp += 1
        elif v == "struct" or v == "union":
            tp += 1
            base = struct_spec(v == "union")
            seen = true
        elif v == "enum":
            tp += 1
            base = enum_spec()
            seen = true
        elif not seen:
            let s = find(v)
            if s != nil and s.kind == "typedef":
                base = s.ty
                seen = true
                tp += 1
            else:
                break
        else:
            break
    if not seen:
        err("expected a type")
    let ty = base
    if size == "short":
        ty = T_USHORT if sign == 2 else T_SHORT
    elif (size == "long" or size == "longlong") and base == T_DOUBLE:
        ty = T_DOUBLE                      # long double is a double here
    elif size == "long" or size == "longlong":
        ty = T_ULONG if sign == 2 else T_LONG
    elif base == nil or base == T_INT or base == T_CHAR:
        if base == T_CHAR:
            ty = T_UCHAR if sign == 2 else T_CHAR
        else:
            ty = T_UINT if sign == 2 else T_INT
    return [ty, storage]

func struct_spec(is_union):
    let tag = nil
    if toks[tp].k == "id":
        tag = toks[tp].v
        tp += 1
    let st = nil
    if tag != nil and has(tags, tag):
        st = tags[tag]
    else:
        st = {k: "struct", c: 0, sz: 0, al: 1, un: false, mem: [], tag: tag, done: false, union: is_union}
        if tag != nil:
            tags[tag] = st
    if accept("{"):
        if st.done:
            err("redefinition of struct " .. to_string(tag))
        let off = 0              # union: the size so far
        let bo = 0               # struct: the bit offset of the next member
        let al = 1
        while not is_p("}"):
            let ds = declspec()
            if is_p(";"):
                # an anonymous struct / union member (C11)
                if ds[0].k != "struct":
                    err("a member needs a name")
                let a2 = ds[0].al
                if is_union:
                    st.mem.append({name: nil, ty: ds[0], off: 0, bf: false})
                    off = imax(off, ds[0].sz)
                else:
                    bo = align_up((bo + 7) // 8, a2) * 8
                    st.mem.append({name: nil, ty: ds[0], off: bo // 8, bf: false})
                    bo += ds[0].sz * 8
                al = imax(al, a2)
            while not is_p(";"):
                let d = declarator(ds[0])
                let w = -1
                if accept(":"):
                    w = const_int()
                if d.name == nil and w < 0:
                    err("a member needs a name")
                let a = d.ty.al
                let ut = d.ty
                if w >= 0:
                    let u = ut.sz * 8
                    if w > u:
                        err("bit-field wider than its type")
                    if is_union:
                        if d.name != nil:
                            st.mem.append({name: d.name, ty: {k: ut.k, c: 1, sz: ut.sz, un: ut.un, al: ut.al, bw: w, bs: 0}, off: 0, bf: true})
                        off = imax(off, ut.sz)
                    elif w == 0:
                        bo = align_up(bo, u)
                    else:
                        if bo // u != (bo + w - 1) // u:
                            bo = align_up(bo, u)
                        let uoff = (bo // u) * ut.sz
                        if d.name != nil:
                            st.mem.append({name: d.name, ty: {k: ut.k, c: 1, sz: ut.sz, un: ut.un, al: ut.al, bw: w, bs: bo - uoff * 8}, off: uoff, bf: true})
                        bo += w
                    if w > 0:
                        al = imax(al, a)
                else:
                    if is_union:
                        st.mem.append({name: d.name, ty: d.ty, off: 0, bf: false})
                        off = imax(off, d.ty.sz)
                    else:
                        bo = align_up((bo + 7) // 8, a) * 8
                        st.mem.append({name: d.name, ty: d.ty, off: bo // 8, bf: false})
                        bo += d.ty.sz * 8
                    al = imax(al, a)
                if not accept(","):
                    break
            expect(";")
        if not is_union:
            off = (bo + 7) // 8
        expect("}")
        st.sz = align_up(off, al)
        st.al = al
        st.done = true
    return st

func imax(a, b):
    return a if a > b else b

func enum_spec():
    if toks[tp].k == "id" and not (peek2().k == "p" and peek2().v == "{") and false:
        pass
    if toks[tp].k == "id":
        tp += 1
    if accept("{"):
        let v = 0
        while not is_p("}"):
            let name = ident()
            if accept("="):
                v = const_int()
            declare(name, {kind: "const", val: v, ty: T_INT})
            v += 1
            if not accept(","):
                break
        expect("}")
    return T_INT

# a declarator: returns {name, ty}
func declarator(base):
    while is_p("*"):
        tp += 1
        base = ptr(base)
        while is_id("const") or is_id("volatile") or is_id("restrict"):
            tp += 1
    # a parenthesised declarator: (*name) ...
    if is_p("(") and (peek2().k == "p" and (peek2().v == "*" or peek2().v == "(")):
        let save = tp
        tp += 1
        let depth = 1
        while depth > 0:
            if is_p("("):
                depth += 1
            elif is_p(")"):
                depth -= 1
            tp += 1
        let ty = decl_suffix(base)
        let endp = tp
        tp = save + 1
        let r = declarator(ty)
        expect(")")
        tp = endp
        return r
    let name = nil
    if toks[tp].k == "id" and not (toks[tp].v in TYPE_SET):
        name = toks[tp].v
        tp += 1
    let ty = decl_suffix(base)
    return {name: name, ty: ty}

# does the array dimension at tp (up to the ']') name a variable?
func is_vla_dim():
    let k = tp
    let depth = 0
    while not (toks[k].k == "p" and toks[k].v == "]" and depth == 0):
        let t = toks[k]
        if t.k == "eof":
            return false
        if t.k == "p" and (t.v == "[" or t.v == "("):
            depth += 1
        elif t.k == "p" and (t.v == "]" or t.v == ")"):
            depth -= 1
        elif t.k == "id" and t.v != "sizeof":
            let sy = find(t.v)
            if sy != nil and (sy.kind == "local" or sy.kind == "global" or sy.kind == "vla"):
                return true
        k += 1
    return false

let vla_tp = 0
func decl_suffix(ty):
    if is_p("["):
        let dims = []
        while accept("["):
            if is_p("]"):
                dims.append(-1)
            elif cur_fn != nil and is_vla_dim():
                dims.append(-4)
                vla_tp = tp
                while not is_p("]"):
                    tp += 1
            else:
                dims.append(const_int())
            expect("]")
        let i = len(dims) - 1
        while i >= 0:
            ty = arr(ty, dims[i])
            if dims[i] == -4:
                ty.vtp = vla_tp
            i -= 1
        return ty
    if is_p("("):
        tp += 1
        let ft = {k: "func", c: 0, sz: 1, al: 1, un: false, ret: ty, params: [], pnames: [], va: false, proto: false}
        if is_id("void") and peek2().k == "p" and peek2().v == ")":
            tp += 1
            ft.proto = true
        elif not is_p(")"):
            ft.proto = true
            while true:
                if accept("..."):
                    ft.va = true
                    break
                let ds = declspec()
                let d = declarator(ds[0])
                let pt = d.ty
                if pt.k == "arr":
                    pt = ptr(pt.b)
                elif pt.k == "func":
                    pt = ptr(pt)
                ft.params.append(pt)
                ft.pnames.append(d.name)
                if not accept(","):
                    break
        expect(")")
        return ft
    return ty

func type_name():
    let ds = declspec()
    let d = declarator(ds[0])
    return d.ty


# ===================================================================== x86-64 encoder (machine code is written directly, no assembler: this is what makes LPCC fast)
const RAX = 0
const RCX = 1
const RDX = 2
const RSP = 4
const RBP = 5
const RSI = 6
const RDI = 7
const R8 = 8
const R9 = 9
const R10 = 10
const R11 = 11

# the code of finished functions is moved into compact byte buffers (a Sprint array costs 16 bytes per byte); positions stay absolute
func cpos():
    return cbase + len(code)

func flush_code():
    let n = len(code)
    if n == 0:
        return nil
    let ch = typed.u8(n)
    ch.set_from(code, 0)
    cchunks.append(ch)
    cstarts.append(cbase)
    cbase += n
    code = []

# resolve the jumps of the function that just ended, then flush
func end_function():
    let i = 0
    while i < len(fixl):
        let pos = fixl[i]
        let target = labpos[fixl[i + 1]]
        if target < 0:
            fail("a label is used but never defined (goto?)")
        put32(code, pos - cbase, target - (pos + 4))
        i += 2
    fixl = []
    flush_code()

func b1(x):
    code.append(x & 255)

func b4(x):
    code.append(x & 255)
    code.append((x >> 8) & 255)
    code.append((x >> 16) & 255)
    code.append((x >> 24) & 255)

func rexop(w, reg, rm, force):
    let v = (8 if w else 0) | (4 if reg >= 8 else 0) | (1 if rm >= 8 else 0)
    if v != 0 or force:
        code.append(0x40 | v)

# op reg, rm (both registers)
func rr(w, op, reg, rm):
    let rv = (8 if w else 0) | (4 if reg >= 8 else 0) | (1 if rm >= 8 else 0)
    if rv != 0:
        code.append(0x40 | rv)
    if op > 255:
        code.append(op >> 8)
    code.append(op & 255)
    code.append(0xC0 | ((reg & 7) << 3) | (rm & 7))

# op reg, [base + disp]
func rm_mem(w, op, reg, base, disp):
    let rv = (8 if w else 0) | (4 if reg >= 8 else 0) | (1 if base >= 8 else 0)
    if rv != 0:
        code.append(0x40 | rv)
    if op > 255:
        code.append(op >> 8)
    code.append(op & 255)
    let mod = 0
    if disp == 0 and (base & 7) != 5:
        mod = 0
    elif disp >= -128 and disp <= 127:
        mod = 1
    else:
        mod = 2
    code.append((mod << 6) | ((reg & 7) << 3) | (base & 7))
    if (base & 7) == 4:
        code.append(0x24)
    if mod == 1:
        code.append(disp & 255)
    elif mod == 2:
        b4(disp)

func i_mov_ri(r, imm):
    if imm >= 0 and imm <= 0xffffffff:
        if r >= 8:
            code.append(0x41)
        code.append(0xB8 + (r & 7))
        b4(imm)
    elif imm >= -2147483648 and imm < 0:
        rexop(true, 0, r, false)
        code.append(0xC7)
        code.append(0xC0 | (r & 7))
        b4(imm)
    else:
        code.append(0x48 | (1 if r >= 8 else 0))
        code.append(0xB8 + (r & 7))
        b4(imm)
        b4(imm >> 32)

func i_mov_rr(d, sr):
    rr(true, 0x89, sr, d)
func i_mov_rr32(d, sr):
    rr(false, 0x89, sr, d)

# loads into a register: kind q (64), d (32, zero extended), sd (32 sign extended), bz / bs (byte), wz / ws (word)
func i_ld(r, base, disp, kind):
    if kind == "q":
        rm_mem(true, 0x8B, r, base, disp)
    elif kind == "d":
        rm_mem(false, 0x8B, r, base, disp)
    elif kind == "sd":
        rm_mem(true, 0x63, r, base, disp)
    elif kind == "bz":
        rm_mem(false, 0x0FB6, r, base, disp)
    elif kind == "bs":
        rm_mem(true, 0x0FBE, r, base, disp)
    elif kind == "wz":
        rm_mem(false, 0x0FB7, r, base, disp)
    else:
        rm_mem(true, 0x0FBF, r, base, disp)

# stores of the low part of register r (size 1, 2, 4, 8)
func i_st(base, disp, r, size):
    if size == 1:
        # (the byte registers sil / dil need a REX prefix: only al is stored here, but r8-r15 would too)
        rexop(false, r, base, r >= 4)
        code.append(0x88)
        modrm_tail(r, base, disp)
    elif size == 2:
        code.append(0x66)
        rm_mem(false, 0x89, r, base, disp)
    elif size == 4:
        rm_mem(false, 0x89, r, base, disp)
    else:
        rm_mem(true, 0x89, r, base, disp)

func modrm_tail(reg, base, disp):
    let mod = 0
    if disp == 0 and (base & 7) != 5:
        mod = 0
    elif disp >= -128 and disp <= 127:
        mod = 1
    else:
        mod = 2
    code.append((mod << 6) | ((reg & 7) << 3) | (base & 7))
    if (base & 7) == 4:
        code.append(0x24)
    if mod == 1:
        code.append(disp & 255)
    elif mod == 2:
        b4(disp)

func i_lea(r, base, disp):
    rm_mem(true, 0x8D, r, base, disp)

func i_push(r):
    if r >= 8:
        code.append(0x41)
    code.append(0x50 + (r & 7))
func i_pop(r):
    if r >= 8:
        code.append(0x41)
    code.append(0x58 + (r & 7))

const ALU_OPS = {add: 0x01, or: 0x09, and: 0x21, sub: 0x29, xor: 0x31, cmp: 0x39}
const ALU_EXT = {add: 0, or: 1, and: 4, sub: 5, xor: 6, cmp: 7}

func i_alu(op, d, sr):
    rr(true, ALU_OPS[op], sr, d)
func i_alu_ri(op, r, imm):
    rexop(true, 0, r, false)
    if imm >= -128 and imm <= 127:
        code.append(0x83)
        code.append(0xC0 | (ALU_EXT[op] << 3) | (r & 7))
        code.append(imm & 255)
    else:
        code.append(0x81)
        code.append(0xC0 | (ALU_EXT[op] << 3) | (r & 7))
        b4(imm)

func i_imul(d, sr):
    rr(true, 0x0FAF, d, sr)
func i_imul_ri(d, sr, imm):
    rr(true, 0x69, d, sr)
    b4(imm)
func i_shift_imm(kind, r, n):
    rexop(true, 0, r, false)
    code.append(0xC1)
    code.append(0xC0 | ({shl: 4, shr: 5, sar: 7}[kind] << 3) | (r & 7))
    code.append(n)
# shl / shr / sar of rax by cl
func i_shift(kind):
    code.append(0x48)
    code.append(0xD3)
    code.append({shl: 0xE0, shr: 0xE8, sar: 0xF8}[kind])
# neg / not / div / idiv of a register
func i_unary(kind, r):
    rexop(true, 0, r, false)
    code.append(0xF7)
    code.append(0xC0 | ({not: 2, neg: 3, div: 6, idiv: 7}[kind] << 3) | (r & 7))
func i_cqo():
    code.append(0x48)
    code.append(0x99)
func i_test_rax():
    code.append(0x48)
    code.append(0x85)
    code.append(0xC0)
const CCS = {e: 4, ne: 5, b: 2, ae: 3, be: 6, a: 7, l: 12, ge: 13, le: 14, g: 15}
let set_cc = ""
let set_pos = -1
let set_end = -1
let last_lab = -1
func i_setcc(cc):
    code.append(0x0F)
    code.append(0x90 + CCS[cc])
    code.append(0xC0)
    set_cc = cc
    set_pos = cpos()
func i_movzx_al():
    code.append(0x0F)
    code.append(0xB6)
    code.append(0xC0)
    set_end = cpos() if set_pos == cpos() - 3 else -1

const CC_INV = {e: "ne", ne: "e", b: "ae", ae: "b", be: "a", a: "be", l: "ge", ge: "l", le: "g", g: "le"}

# branch when the value in rax is zero (jz) / not zero (jnz); a comparison that was just turned into 0 / 1 is branched on directly
func i_jz(l):
    if cpos() == set_end and last_lab != set_end:
        code.pop()
        code.pop()
        code.pop()
        code.pop()
        code.pop()
        code.pop()
        i_jcc(CC_INV[set_cc], l)
        return nil
    i_test_rax()
    i_jcc("e", l)
func i_jnz(l):
    if cpos() == set_end and last_lab != set_end:
        let k = 0
        while k < 6:
            code.pop()
            k += 1
        i_jcc(set_cc, l)
        return nil
    i_test_rax()
    i_jcc("ne", l)
func i_zero_eax():
    code.append(0x31)
    code.append(0xC0)
func i_syscall():
    code.append(0x0F)
    code.append(0x05)
func i_ret():
    code.append(0xC3)
func i_rep(kind):
    code.append(0xF3)
    if kind == "movsb":
        code.append(0xA4)
    elif kind == "stosb":
        code.append(0xAA)
    else:
        code.append(0x48)
        code.append(0xA5)

# conversions of rax: byte / word / dword, signed or not
func i_ext(bits, un, r):
    if bits == 8:
        rr(not un, 0x0FB6 if un else 0x0FBE, r, r)
    elif bits == 16:
        rr(not un, 0x0FB7 if un else 0x0FBF, r, r)
    elif un:
        rr(false, 0x89, r, r)
    else:
        rr(true, 0x63, r, r)

# ----- labels and symbols
func nl():
    labpos.append(-1)
    return len(labpos) - 1
func lab(l):
    labpos[l] = cpos()
    last_lab = cpos()
func i_jmp(l):
    code.append(0xE9)
    fixl.append(cpos())
    fixl.append(l)
    b4(0)
func i_jcc(cc, l):
    code.append(0x0F)
    code.append(0x80 + CCS[cc])
    fixl.append(cpos())
    fixl.append(l)
    b4(0)
func i_call_sym(name):
    code.append(0xE8)
    fixs.append([cpos(), name, 0])
    b4(0)
func i_call_r(r):
    if r >= 8:
        code.append(0x41)
    code.append(0xFF)
    code.append(0xD0 | (r & 7))
# lea r, [rip + symbol]
func i_mov_sym(r, name):
    rexop(true, r, 0, false)
    code.append(0x8D)
    code.append(((r & 7) << 3) | 5)
    fixs.append([cpos(), name, 2])
    b4(0)

# ----- data
func dlabel(name, al):
    while len(dbytes) % al != 0:
        dbytes.append(0)
    syms[name] = ["d", len(dbytes)]
func dzero(n):
    for i in range(n):
        dbytes.append(0)
func dint(v, size):
    if v < 0 and size < 8:
        v += 1 << (size * 8)
    for i in range(size):
        dbytes.append((v >> (8 * i)) & 255)
func dptr(name, off):
    dfix.append([len(dbytes), name, off])
    dzero(8)

# ===================================================================== floating point
# double / float values live in rax as their IEEE bit patterns (a float zero extended); SSE registers are only used inside one operation
func f64_bits(x):
    let neg = x < 0.0
    if neg:
        x = -x
    if x == 0.0:
        return -9223372036854775807 - 1 if neg else 0
    let e = 0
    while x >= 4294967296.0:
        x = x / 4294967296.0
        e += 32
    while x >= 2.0:
        x = x / 2.0
        e += 1
    while x < 1.0:
        x = x * 2.0
        e -= 1
    let bits = ((e + 1023) << 52) + to_int((x - 1.0) * 4503599627370496.0 + 0.5)
    if neg:
        bits = bits - 9223372036854775807 - 1
    return bits

func f32_bits(x):
    let neg = x < 0.0
    if neg:
        x = -x
    if x == 0.0:
        return 2147483648 if neg else 0
    let e = 0
    while x >= 2.0:
        x = x / 2.0
        e += 1
    while x < 1.0:
        x = x * 2.0
        e -= 1
    let bits = ((e + 127) << 23) + to_int((x - 1.0) * 8388608.0 + 0.5)
    if neg:
        bits += 2147483648
    return bits

# op xmm/gpr, xmm/gpr with an optional mandatory prefix
func sse(pre, op, x, y, w):
    if pre != 0:
        code.append(pre)
    rexop(w, x, y, false)
    code.append(0x0F)
    code.append(op)
    code.append(0xC0 | ((x & 7) << 3) | (y & 7))

# xmm x <- rax-like register r (double: movq, float: movd)
func to_x(x, r, dbl):
    sse(0x66, 0x6E, x, r, dbl)
func from_x(r, x, dbl):
    sse(0x66, 0x7E, x, r, dbl)

# ===================================================================== code generation helpers
func load_ty(t, dst = RAX, base = RAX, disp = 0):
    if t.k == "char":
        i_ld(dst, base, disp, "bz" if t.un else "bs")
    elif t.k == "short":
        i_ld(dst, base, disp, "wz" if t.un else "ws")
    elif t.k == "int":
        i_ld(dst, base, disp, "d" if t.un else "sd")
    else:
        i_ld(dst, base, disp, "q")

func store_ty(t, r):
    if t.sz == 1:
        i_st(r, 0, RAX, 1)
    elif t.sz == 2:
        i_st(r, 0, RAX, 2)
    elif t.sz == 4:
        i_st(r, 0, RAX, 4)
    else:
        i_st(r, 0, RAX, 8)

# value in rax converted from type a to type b
func conv(a, b):
    if (b.c == 2):
        let dbl = b.k == "double"
        if (a.c == 2):
            if a.k != b.k:
                to_x(0, RAX, a.k == "double")
                sse(0xF3 if a.k == "float" else 0xF2, 0x5A, 0, 0, false)
                from_x(RAX, 0, dbl)
        elif (a.c == 1):
            if a.un and a.sz == 8:
                # unsigned 64 bit: values with the top bit set are halved (keeping the low bit sticky), converted and doubled
                let lneg = nl()
                let lend = nl()
                i_test_rax()
                i_jcc("l", lneg)
                sse(0xF2 if dbl else 0xF3, 0x2A, 0, RAX, true)
                i_jmp(lend)
                lab(lneg)
                i_mov_rr(RCX, RAX)
                i_shift_imm("shr", RAX, 1)
                i_alu_ri("and", RCX, 1)
                i_alu("or", RAX, RCX)
                sse(0xF2 if dbl else 0xF3, 0x2A, 0, RAX, true)
                sse(0xF2 if dbl else 0xF3, 0x58, 0, 0, false)
                lab(lend)
            else:
                sse(0xF2 if dbl else 0xF3, 0x2A, 0, RAX, true)
            from_x(RAX, 0, dbl)
        return nil
    if (a.c == 2) and (b.c == 1):
        to_x(0, RAX, a.k == "double")
        sse(0xF2 if a.k == "double" else 0xF3, 0x2C, RAX, 0, true)
        a = T_LONG
    if not (b.c == 1):
        return nil
    if b.sz > a.sz and (a.sz < 8):
        return nil
    if b.sz == a.sz and b.un == a.un:
        return nil
    if b.sz == 1:
        i_ext(8, b.un, RAX)
    elif b.sz == 2:
        i_ext(16, b.un, RAX)
    elif b.sz == 4:
        i_ext(32, b.un, RAX)

# an integer constant loaded into rax; remembered, so that the operators that follow can fold it
func emit_lit(v, ty):
    lit_start = len(code)
    i_mov_ri(RAX, v)
    lit_end = cpos()
    lit_val = v
    lit_ty = ty

# v as a value of the integer type t (nil when it cannot be represented here)
func wrap_to(v, t):
    if t.sz == 4:
        v = v & 4294967295
        if not t.un and v >= 2147483648:
            v -= 4294967296
        return v
    if t.sz == 8 and t.un and v < 0:
        return nil
    return v

func fold(op, av, at, bv, bt):
    if av > 4611686018427387904 or av < -4611686018427387904 or bv > 4611686018427387904 or bv < -4611686018427387904:
        return nil
    if op == "<<" or op == ">>":
        let rt = promote(at)
        let x = wrap_to(av, rt)
        if x == nil or bv < 0 or bv > 31:
            return nil
        if op == "<<":
            return [wrap_to(x << bv, rt), rt]
        return [x >> bv, rt]
    let ct = arith(at, bt)
    let x = wrap_to(av, ct)
    let y = wrap_to(bv, ct)
    if x == nil or y == nil:
        return nil
    let r = nil
    if op == "+":
        r = x + y
    elif op == "-":
        r = x - y
    elif op == "*":
        if abs_i(x) > 2147483647 or abs_i(y) > 2147483647:
            return nil
        r = x * y
    elif op == "/" or op == "%":
        if y == 0:
            return nil
        r = c_div(x, y) if op == "/" else c_mod(x, y)
    elif op == "&":
        r = x & y
    elif op == "|":
        r = x | y
    elif op == "^":
        r = x ^ y
    elif op == "==":
        return [1 if x == y else 0, T_INT]
    elif op == "!=":
        return [1 if x != y else 0, T_INT]
    elif op == "<":
        return [1 if x < y else 0, T_INT]
    elif op == ">":
        return [1 if x > y else 0, T_INT]
    elif op == "<=":
        return [1 if x <= y else 0, T_INT]
    elif op == ">=":
        return [1 if x >= y else 0, T_INT]
    else:
        return nil
    r = wrap_to(r, ct)
    if r == nil:
        return nil
    return [r, ct]

func norm(t):
    if t.sz == 4 and (t.c == 1):
        i_ext(32, t.un, RAX)

# store rax into the bit-field of type t whose unit is at [rdx]; leaves the stored (truncated) value in rax
func bf_store(t):
    let mask = (1 << t.bw) - 1
    i_mov_rr(RCX, RAX)
    i_mov_ri(R8, mask)
    i_alu("and", RAX, R8)
    if t.bs > 0:
        i_shift_imm("shl", RAX, t.bs)
    i_ld(R9, RDX, 0, {1: "bz", 2: "wz", 4: "d", 8: "q"}[t.sz])
    i_mov_ri(R10, ~(mask << t.bs))
    i_alu("and", R9, R10)
    i_alu("or", R9, RAX)
    i_st(RDX, 0, R9, t.sz)
    i_mov_rr(RAX, RCX)
    i_shift_imm("shl", RAX, 64 - t.bw)
    i_shift_imm("shr" if t.un else "sar", RAX, 64 - t.bw)

# rvalue of an expression: loads an lvalue, decays arrays and functions
func ld(v):
    let t = v.ty
    if t.k == "arr":
        return {ty: ptr(t.b), lv: false}
    if t.k == "func":
        return {ty: ptr(t), lv: false}
    if t.k == "struct":
        return v
    if not v.lv:
        return v
    if v.lv == 3 and cpos() == last_lea_end:
        # a local variable that was just addressed with a lea: load it directly instead
        while len(code) > last_lea_start:
            code.pop()
        load_ty(t, RAX, RBP, last_lea_off)
        return {ty: t, lv: false}
    load_ty(t)
    if v.lv == 2:
        i_shift_imm("shl", RAX, 64 - t.bs - t.bw)
        i_shift_imm("shr" if t.un else "sar", RAX, 64 - t.bw)
        return {ty: T_INT if (t.sz <= 4 and (not t.un or t.bw < 32)) else t, lv: false}
    return {ty: t, lv: false}

func alloc(size, al):
    frame = align_up(frame + size, al)
    return -frame

func find_member_opt(st, name):
    for m in st.mem:
        if m.name == name:
            return m
        if m.name == nil and m.ty.k == "struct":
            let r = find_member_opt(m.ty, name)
            if r != nil:
                return {name: name, ty: r.ty, off: m.off + r.off, bf: r.bf}
    return nil

func find_member(st, name):
    let m = find_member_opt(st, name)
    if m == nil:
        err("no member '" .. name .. "'")
    return m

# ===================================================================== expressions
func expr():
    let v = assign()
    while true:
        let t = toks[tp]
        if t.k != "p" or t.v != ",":
            break
        tp += 1
        ld(v)
        v = assign()
    return v

const ASSIGN_OPS = {"=": 1, "+=": 1, "-=": 1, "*=": 1, "/=": 1, "%=": 1, "&=": 1, "|=": 1, "^=": 1, "<<=": 1, ">>=": 1}

func assign():
    let l = ternary()
    let t = toks[tp]
    if t.k == "p" and (t.v in ASSIGN_OPS):
        tp += 1
        if not l.lv:
            err("the left side of an assignment must be an lvalue")
        let op = t.v
        if l.ty.k == "arr" or l.ty.k == "func":
            err("cannot assign to an array or function")
        if l.lv == 2:
            let bt = l.ty
            i_push(RAX)
            if op != "=":
                let cur = ld(l)
                i_push(RAX)
                let r2 = ld(assign())
                i_mov_rr(RCX, RAX)
                i_pop(RAX)
                let res2 = binop_regs(op.slice(0, len(op) - 1), cur, r2)
                conv(res2.ty, bt)
            else:
                let r3 = ld(assign())
                conv(r3.ty, bt)
            i_pop(RDX)
            bf_store(bt)
            return {ty: T_INT if (bt.sz <= 4 and (not bt.un or bt.bw < 32)) else bt, lv: false}
        if op == "=":
            i_push(RAX)
            let r = ld(assign())
            if l.ty.k == "struct":
                i_mov_rr(RSI, RAX)
                i_pop(RDI)
                i_mov_ri(RCX, l.ty.sz)
                i_mov_rr(RDX, RDI)
                i_rep("movsb")
                i_mov_rr(RAX, RDX)
                return {ty: l.ty, lv: true}
            conv(r.ty, l.ty)
            i_pop(RDX)
            store_ty(l.ty, RDX)
            return {ty: l.ty, lv: false}
        # compound: address in rax
        i_push(RAX)
        load_ty(l.ty)
        i_push(RAX)
        let r = ld(assign())
        i_mov_rr(RCX, RAX)
        i_pop(RAX)
        let res = binop_regs(op.slice(0, len(op) - 1), {ty: l.ty, lv: false}, r)
        conv(res.ty, l.ty)
        i_pop(RDX)
        store_ty(l.ty, RDX)
        return {ty: l.ty, lv: false}
    return l

func ternary():
    let c = binary(1)
    let qt = toks[tp]
    if qt.k == "p" and qt.v == "?":
        tp += 1
        ld(c)
        let le = nl()
        let lend = nl()
        i_jz(le)
        let a = ld(expr())
        let lca = nl()
        i_jmp(lca)
        expect(":")
        lab(le)
        let b = ld(ternary())
        let rt = nil
        if (a.ty.c == 2) or (b.ty.c == 2):
            rt = T_DOUBLE if (a.ty.k == "double" or b.ty.k == "double") else T_FLOAT
        elif (a.ty.c == 1) and (b.ty.c == 1):
            rt = arith(a.ty, b.ty)
        else:
            rt = a.ty if a.ty.k == "ptr" else b.ty
        conv(b.ty, rt)
        i_jmp(lend)
        lab(lca)
        conv(a.ty, rt)
        lab(lend)
        return {ty: rt, lv: false}
    return c

const BIN_PREC = {"||": 1, "&&": 2, "|": 3, "^": 4, "&": 5, "==": 6, "!=": 6, "<": 7, ">": 7, "<=": 7, ">=": 7, "<<": 8, ">>": 8, "+": 9, "-": 9, "*": 10, "/": 10, "%": 10}

# precedence climbing: operators of precedence >= minp
func binary(minp):
    let l = cast_expr()
    while true:
        let t = toks[tp]
        if t.k != "p" or not (t.v in BIN_PREC):
            break
        let prec = BIN_PREC[t.v]
        if prec < minp:
            break
        let op = t.v
        tp += 1
        if op == "&&" or op == "||":
            ld(l)
            let lend = nl()
            let lshort = nl()
            if op == "&&":
                i_jz(lshort)
            else:
                i_jnz(lshort)
            ld(binary(prec + 1))
            i_test_rax()
            i_setcc("ne")
            i_movzx_al()
            i_jmp(lend)
            lab(lshort)
            i_mov_ri(RAX, 0 if op == "&&" else 1)
            lab(lend)
            l = {ty: T_INT, lv: false}
            continue
        let a = ld(l)
        let lhs_lit = cpos() == lit_end and (a.ty.c == 1)
        let l_start = lit_start
        let l_val = lit_val
        let sb = simple_operand(prec)
        if sb != nil:
            if sop_lit and (sb.ty.c == 1) and (a.ty.c == 1):
                if lhs_lit:
                    let fr = fold(op, l_val, a.ty, sop_val, sb.ty)
                    if fr != nil:
                        while len(code) > l_start:
                            code.pop()
                        emit_lit(fr[0], fr[1])
                        l = {ty: fr[1], lv: false}
                        continue
                elif op == "*" or ((op == "/" or op == "%") and arith(a.ty, sb.ty).un):
                    # a power of two as the right operand: shift / mask instead of imul / div
                    let k = 0
                    while (1 << k) < sop_val:
                        k += 1
                    if sop_val > 1 and (1 << k) == sop_val and k < 31:
                        while len(code) > sop_start:
                            code.pop()
                        let sct = arith(a.ty, sb.ty)
                        fix_operands(a.ty, sb.ty, sct)
                        if op == "*":
                            i_shift_imm("shl", RAX, k)
                            norm(sct)
                        elif op == "/":
                            i_shift_imm("shr", RAX, k)
                        else:
                            i_alu_ri("and", RAX, sop_val - 1)
                        l = {ty: sct, lv: false}
                        continue
            l = binop_regs(op, a, sb)
            continue
        i_push(RAX)
        let b = ld(binary(prec + 1))
        i_mov_rr(RCX, RAX)
        i_pop(RAX)
        l = binop_regs(op, a, b)
    return l

const END_TOK = {")": 1, ";": 1, ",": 1, "]": 1, "}": 1, ":": 1, "?": 1}

# the right operand of a binary operator when it is a constant or a plain local variable and nothing binds tighter after it: it goes straight into rcx
func simple_operand(prec):
    let t = toks[tp]
    let nx = toks[tp + 1]
    if nx.k != "p":
        return nil
    if not (nx.v in END_TOK):
        if not (nx.v in BIN_PREC) or BIN_PREC[nx.v] > prec:
            return nil
    sop_lit = false
    if t.k == "num":
        tp += 1
        sop_start = len(code)
        i_mov_ri(RCX, t.v)
        sop_lit = true
        sop_val = t.v
        if t.lg:
            return {ty: T_ULONG if t.un else T_LONG, lv: false}
        return {ty: T_UINT if t.un else T_INT, lv: false}
    if t.k == "id":
        let sy = find(t.v)
        if sy != nil and sy.kind == "local" and sy.ty.k != "arr" and sy.ty.k != "struct" and sy.ty.k != "func":
            tp += 1
            load_ty(sy.ty, RCX, RBP, sy.off)
            return {ty: sy.ty, lv: false}
    return nil

# left in rax, right in rcx, both rvalues; returns the result descriptor
func binop_regs(op, a, b):
    let pa = a.ty.k == "ptr"
    let pb = b.ty.k == "ptr"
    if (op == "+" or op == "-") and (pa or pb):
        if pa and pb:
            if op == "+":
                err("cannot add two pointers")
            i_alu("sub", RAX, RCX)
            let sz = a.ty.b.sz
            if sz > 1:
                i_cqo()
                i_mov_ri(RCX, sz)
                i_unary("idiv", RCX)
            return {ty: T_LONG, lv: false}
        if pa:
            let sz = a.ty.b.sz
            if sz > 1:
                i_imul_ri(RCX, RCX, sz)
            i_alu("add" if op == "+" else "sub", RAX, RCX)
            return {ty: a.ty, lv: false}
        let sz = b.ty.b.sz
        if sz > 1:
            i_imul_ri(RAX, RAX, sz)
        i_alu("add", RAX, RCX)
        return {ty: b.ty, lv: false}
    if ((a.ty.c == 2) or (b.ty.c == 2)) and not pa and not pb:
        if not ((a.ty.c == 2) or (a.ty.c == 1)) or not ((b.ty.c == 2) or (b.ty.c == 1)):
            err("invalid operands to '" .. op .. "'")
        let fct = T_DOUBLE if (a.ty.k == "double" or b.ty.k == "double") else T_FLOAT
        let dbl = fct.k == "double"
        conv(a.ty, fct)
        i_mov_rr(RDX, RAX)
        i_mov_rr(RAX, RCX)
        conv(b.ty, fct)
        i_mov_rr(RCX, RAX)
        i_mov_rr(RAX, RDX)
        to_x(0, RAX, dbl)
        to_x(1, RCX, dbl)
        let pre = 0x66 if dbl else 0
        if op == "+" or op == "-" or op == "*" or op == "/":
            sse(0xF2 if dbl else 0xF3, {"+": 0x58, "-": 0x5C, "*": 0x59, "/": 0x5E}[op], 0, 1, false)
            from_x(RAX, 0, dbl)
            return {ty: fct, lv: false}
        if op == "==" or op == "!=":
            sse(pre, 0x2E, 0, 1, false)
            i_setcc("e" if op == "==" else "ne")
        elif op == "<" or op == "<=":
            sse(pre, 0x2E, 1, 0, false)
            i_setcc("a" if op == "<" else "ae")
        elif op == ">" or op == ">=":
            sse(pre, 0x2E, 0, 1, false)
            i_setcc("a" if op == ">" else "ae")
        else:
            err("invalid operands to '" .. op .. "'")
        i_movzx_al()
        return {ty: T_INT, lv: false}
    if op == "==" or op == "!=" or op == "<" or op == ">" or op == "<=" or op == ">=":
        let ct = nil
        if pa or pb:
            ct = T_ULONG
        else:
            ct = arith(a.ty, b.ty)
            fix_operands(a.ty, b.ty, ct)
        i_alu("cmp", RAX, RCX)
        let un = ct.un
        let cc = {"==": "e", "!=": "ne", "<": "b" if un else "l", ">": "a" if un else "g", "<=": "be" if un else "le", ">=": "ae" if un else "ge"}[op]
        i_setcc(cc)
        i_movzx_al()
        return {ty: T_INT, lv: false}
    if not (a.ty.c == 1) or not (b.ty.c == 1):
        err("invalid operands to '" .. op .. "'")
    if op == "<<" or op == ">>":
        let rt = promote(a.ty)
        conv(a.ty, rt)
        if op == "<<":
            i_shift("shl")
        else:
            i_shift("shr" if rt.un else "sar")
        norm(rt)
        return {ty: rt, lv: false}
    let ct = arith(a.ty, b.ty)
    fix_operands(a.ty, b.ty, ct)
    if op == "+":
        i_alu("add", RAX, RCX)
    elif op == "-":
        i_alu("sub", RAX, RCX)
    elif op == "*":
        i_imul(RAX, RCX)
    elif op == "/" or op == "%":
        if ct.un:
            rr(false, 0x31, RDX, RDX)
            i_unary("div", RCX)
        else:
            i_cqo()
            i_unary("idiv", RCX)
        if op == "%":
            i_mov_rr(RAX, RDX)
    elif op == "&":
        i_alu("and", RAX, RCX)
    elif op == "|":
        i_alu("or", RAX, RCX)
    elif op == "^":
        i_alu("xor", RAX, RCX)
    else:
        err("unknown operator " .. op)
    norm(ct)
    return {ty: ct, lv: false}

# bring rax (type a) and rcx (type b) to the common type ct (only 4-byte types need work: the registers always hold a sign or zero extended value)
func fix_operands(a, b, ct):
    if ct.sz != 4:
        return nil
    if need_fix(a, ct):
        i_ext(32, ct.un, RAX)
    if need_fix(b, ct):
        i_ext(32, ct.un, RCX)

func need_fix(ft, ct):
    if ft.sz > 4:
        return true
    if ft.sz == 4:
        return ft.un != ct.un
    return ct.un and not ft.un

func cast_expr():
    let ct = toks[tp]
    if ct.k == "p" and ct.v == "(" and type_start_at(tp + 1):
        let save = tp
        tp += 1
        let ty = type_name()
        expect(")")
        if is_p("{"):
            # compound literal: an unnamed object in the frame
            if ty.k == "arr" and ty.n < 0:
                ty = arr(ty.b, init_count())
            let off = alloc(imax(ty.sz, 1), ty.al)
            i_lea(RDI, RBP, off)
            i_zero_eax()
            i_mov_ri(RCX, ty.sz)
            i_rep("stosb")
            init_local(ty, off)
            i_lea(RAX, RBP, off)
            return postfix({ty: ty, lv: true})
        let v = ld(cast_expr())
        if ty.k == "void":
            return {ty: T_VOID, lv: false}
        if (ty.c == 1) or (ty.c == 2):
            if v.ty.k == "struct":
                err("cannot cast a struct")
            conv(v.ty, ty)
        return {ty: ty, lv: false}
    return unary()

func unary():
    let t = toks[tp]
    if t.k == "p":
        let v = t.v
        if v == "-" or v == "+" or v == "~" or v == "!":
            tp += 1
            let a = ld(cast_expr())
            if v == "-" and (a.ty.c == 2):
                i_mov_ri(RCX, -9223372036854775807 - 1 if a.ty.k == "double" else 2147483648)
                i_alu("xor", RAX, RCX)
                return {ty: a.ty, lv: false}
            if v == "-" and cpos() == lit_end and (a.ty.c == 1):
                let rt0 = promote(a.ty)
                let fv = wrap_to(-lit_val, rt0)
                if fv != nil:
                    while len(code) > lit_start:
                        code.pop()
                    emit_lit(fv, rt0)
                    return {ty: rt0, lv: false}
            if v == "-":
                i_unary("neg", RAX)
                let rt = promote(a.ty)
                norm(rt)
                return {ty: rt, lv: false}
            if v == "~" and cpos() == lit_end and (a.ty.c == 1):
                let rt1 = promote(a.ty)
                let fv1 = wrap_to(~lit_val, rt1)
                if fv1 != nil:
                    while len(code) > lit_start:
                        code.pop()
                    emit_lit(fv1, rt1)
                    return {ty: rt1, lv: false}
            if v == "~":
                i_unary("not", RAX)
                let rt = promote(a.ty)
                norm(rt)
                return {ty: rt, lv: false}
            if v == "!":
                i_test_rax()
                i_setcc("e")
                i_movzx_al()
                return {ty: T_INT, lv: false}
            return {ty: promote(a.ty), lv: false}
        if v == "*":
            tp += 1
            let a = ld(cast_expr())
            if a.ty.k != "ptr":
                err("cannot dereference a non-pointer")
            return {ty: a.ty.b, lv: true}
        if v == "&":
            tp += 1
            let a = cast_expr()
            if not a.lv or a.lv == 2:
                err("cannot take the address of a value")
            return {ty: ptr(a.ty), lv: false}
        if v == "++" or v == "--":
            tp += 1
            let a = unary()
            return incdec(a, v == "++", false)
    if t.k == "id" and t.v == "_Alignof":
        tp += 1
        expect("(")
        let ty = type_name()
        expect(")")
        emit_lit(ty.al, T_ULONG)
        return {ty: T_ULONG, lv: false}
    if t.k == "id" and t.v == "sizeof":
        tp += 1
        let ty = nil
        if is_p("(") and type_start_at(tp + 1):
            tp += 1
            ty = type_name()
            expect(")")
        else:
            vla_last = 0
            ty = expr_type_unary()
            if vla_last != 0 and ty.k == "arr":
                i_ld(RAX, RBP, vla_last, "q")           # sizeof of a variable length array is known at run time
                return {ty: T_ULONG, lv: false}
        emit_lit(ty.sz, T_ULONG)
        return {ty: T_ULONG, lv: false}
    return postfix()

func incdec(a, plus, post):
    if not a.lv:
        err("++ and -- need an lvalue")
    let step = a.ty.b.sz if a.ty.k == "ptr" else 1
    i_mov_rr(RDX, RAX)
    if a.lv == 2:
        let bt = a.ty
        ld(a)
        if post:
            i_mov_rr(RSI, RAX)
        i_alu_ri("add" if plus else "sub", RAX, 1)
        bf_store(bt)
        if post:
            i_mov_rr(RAX, RSI)
        return {ty: T_INT, lv: false}
    load_ty(a.ty)
    if post:
        i_mov_rr(R8, RAX)
    if (a.ty.c == 2):
        let dbl = a.ty.k == "double"
        to_x(0, RAX, dbl)
        i_mov_ri(RCX, f64_bits(1.0) if dbl else f32_bits(1.0))
        to_x(1, RCX, dbl)
        sse(0xF2 if dbl else 0xF3, 0x58 if plus else 0x5C, 0, 1, false)
        from_x(RAX, 0, dbl)
    else:
        i_alu_ri("add" if plus else "sub", RAX, step)
    store_ty(a.ty, RDX)
    if post:
        i_mov_rr(RAX, R8)
    return {ty: a.ty, lv: false}

func postfix(v0 = nil):
    let v = primary() if v0 == nil else v0
    while true:
        let pt = toks[tp]
        if pt.k != "p":
            break
        let pv = pt.v
        if pv == "[":
            tp += 1
            let a = ld(v)
            if a.ty.k != "ptr":
                err("subscripted value is not an array or pointer")
            i_push(RAX)
            let i = ld(expr())
            expect("]")
            let sz = a.ty.b.sz
            if sz > 1:
                i_imul_ri(RAX, RAX, sz)
            i_pop(RCX)
            i_alu("add", RAX, RCX)
            v = {ty: a.ty.b, lv: true}
        elif pv == "(":
            tp += 1
            v = call(v)
        elif pv == ".":
            tp += 1
            let name = ident()
            if v.ty.k != "struct":
                err("request for member '" .. name .. "' in something that is not a struct")
            let m = find_member(v.ty, name)
            if m.off > 0:
                i_alu_ri("add", RAX, m.off)
            v = {ty: m.ty, lv: 2 if m.bf else true}
        elif pv == "->":
            tp += 1
            let name = ident()
            let a = ld(v)
            if a.ty.k != "ptr" or a.ty.b.k != "struct":
                err("-> needs a pointer to a struct")
            let m = find_member(a.ty.b, name)
            if m.off > 0:
                i_alu_ri("add", RAX, m.off)
            v = {ty: m.ty, lv: 2 if m.bf else true}
        elif pv == "++" or pv == "--":
            tp += 1
            v = incdec(v, pv == "++", true)
        else:
            break
    return v

const ARG_REGS = [7, 6, 2, 1, 8, 9]

# ---- System V argument classification: which register or stack slot each argument takes
# the class of every eightbyte of a struct: 1 integer, 2 sse (nil: passed in memory, larger than 16 bytes)
func leaf_cls(ty, base, cls):
    if ty.k == "struct":
        for m in ty.mem:
            leaf_cls(m.ty, base + m.off, cls)
    elif ty.k == "arr":
        for i in range(ty.n):
            leaf_cls(ty.b, base + i * ty.b.sz, cls)
    else:
        let j = base // 8
        let c = 2 if (ty.c == 2) else 1
        if j < len(cls) and (cls[j] == 0 or (cls[j] == 2 and c == 1)):
            cls[j] = c

func struct_classes(ty):
    if ty.sz > 16:
        return nil
    let cls = []
    for i in range((ty.sz + 7) // 8):
        cls.append(0)
    leaf_cls(ty, 0, cls)
    return cls

func abi_plan(types, ni0):
    let items = []
    let ni = ni0
    let nx = 0
    let ns = 0
    for t in types:
        let it = {t: t, regs: [], m: 1, mem: false}
        if t.k == "struct":
            it.m = (t.sz + 7) // 8
            let cls = struct_classes(t)
            if cls == nil:
                it.mem = true
            else:
                let need_x = 0
                for c in cls:
                    if c == 2:
                        need_x += 1
                if ni + (len(cls) - need_x) <= 6 and nx + need_x <= 8:
                    for c in cls:
                        if c == 2:
                            it.regs.append([1, nx])
                            nx += 1
                        else:
                            it.regs.append([0, ni])
                            ni += 1
                else:
                    it.mem = true
        elif (t.c == 2):
            if nx < 8:
                it.regs.append([1, nx])
                nx += 1
            else:
                it.mem = true
        elif ni < 6:
            it.regs.append([0, ni])
            ni += 1
        else:
            it.mem = true
        if it.mem:
            it.soff = ns
            ns += it.m
        items.append(it)
    return {items: items, ni: ni, nx: nx, ns: ns}

func call(fv):
    # fv: the callee (a function designator, or a pointer value); the '(' is read
    let ft = nil
    let direct = nil
    let T = 0
    if fv.ty.k == "func":
        ft = fv.ty
        direct = fv.label
        # the designator was just loaded into rax (a lea, 7 bytes): a direct call does not need that
        let nf = len(fixs)
        if nf > 0 and fixs[nf - 1][0] == cpos() - 4 and fixs[nf - 1][1] == direct and fixs[nf - 1][2] == 2:
            fixs.pop()
            let k = 0
            while k < 7:
                code.pop()
                k += 1
    else:
        let p = ld(fv)
        if p.ty.k != "ptr" or p.ty.b.k != "func":
            err("called object is not a function")
        ft = p.ty.b
        i_push(RAX)
        T = 1
    let n = 0
    let atys = []
    let bases = []
    if not is_p(")"):
        while true:
            let a = ld(assign())
            let at = a.ty
            if at.k == "struct":
                let m = (at.sz + 7) // 8
                if m > 0:
                    i_alu_ri("sub", RSP, 8 * m)
                    i_mov_rr(RSI, RAX)
                    i_mov_rr(RDI, RSP)
                    i_mov_ri(RCX, at.sz)
                    i_rep("movsb")
                bases.append(T)
                T += m
            else:
                if n < len(ft.params):
                    if (ft.params[n].c == 1) or (ft.params[n].c == 2):
                        conv(a.ty, ft.params[n])
                        at = ft.params[n]
                elif at.k == "float":
                    conv(at, T_DOUBLE)          # default argument promotion
                    at = T_DOUBLE
                i_push(RAX)
                bases.append(T)
                T += 1
            atys.append(at)
            n += 1
            if not accept(","):
                break
    expect(")")
    let rt = ft.ret
    let hid = 0
    let rtmp = 0
    if rt.k == "struct":
        rtmp = alloc(imax(rt.sz, 16), 8)
        if rt.sz > 16:
            hid = 1
    # System V: the first six integer arguments go to registers, the first eight floating ones to xmm0-7, the rest to the stack (in order)
    let plan = abi_plan(atys, hid)
    for k in range(n):
        let it = plan.items[k]
        let low = 8 * (T - bases[k] - it.m)
        if it.mem:
            continue
        for j in range(len(it.regs)):
            let r = it.regs[j]
            if r[0] == 1:
                code.append(0xF2)
                rm_mem(false, 0x0F10, r[1], RSP, low + 8 * j)
            else:
                i_ld(ARG_REGS[r[1]], RSP, low + 8 * j, "q")
    if direct == nil:
        i_ld(R10, RSP, 8 * (T - 1), "q")
    if hid == 1:
        i_lea(RDI, RBP, rtmp)
    i_mov_rr(R11, RSP)
    i_st(RBP, -8, R11, 8)
    i_alu_ri("and", RSP, -16)
    if plan.ns % 2 == 1:
        i_alu_ri("sub", RSP, 8)
    let q = n - 1
    while q >= 0:
        let it = plan.items[q]
        if it.mem:
            let low = 8 * (T - bases[q] - it.m)
            let j = it.m - 1
            while j >= 0:
                i_ld(RAX, R11, low + 8 * j, "q")
                i_push(RAX)
                j -= 1
        q -= 1
    i_mov_ri(RAX, plan.nx)
    if direct != nil:
        i_call_sym(direct)
    else:
        i_call_r(R10)
    i_ld(RSP, RBP, -8, "q")
    i_alu_ri("add", RSP, 8 * T)
    if (rt.c == 1):
        norm(rt) if rt.sz == 4 else conv(T_LONG, rt)
    elif (rt.c == 2):
        from_x(RAX, 0, rt.k == "double")
    elif rt.k == "struct":
        if rt.sz <= 16:
            let ri = 0
            let rx = 0
            let cls = struct_classes(rt)
            for j in range(len(cls)):
                if cls[j] == 2:
                    code.append(0xF2)
                    rm_mem(false, 0x0F11, rx, RBP, rtmp + 8 * j)
                    rx += 1
                else:
                    i_st(RBP, rtmp + 8 * j, RAX if ri == 0 else RDX, 8)
                    ri += 1
        i_lea(RAX, RBP, rtmp)
        return {ty: rt, lv: true}
    return {ty: rt, lv: false}

const VA_NAMES = {"va_start": 1, "va_arg": 1, "va_end": 1}

func primary():
    let t = toks[tp]
    if t.k == "id" and t.v == "_Generic":
        return generic_select()
    if t.k == "num":
        tp += 1
        let nty = (T_ULONG if t.un else T_LONG) if t.lg else (T_UINT if t.un else T_INT)
        emit_lit(t.v, nty)
        return {ty: nty, lv: false}
    if t.k == "flt":
        tp += 1
        if t.f:
            i_mov_ri(RAX, f32_bits(t.v))
            return {ty: T_FLOAT, lv: false}
        i_mov_ri(RAX, f64_bits(t.v))
        return {ty: T_DOUBLE, lv: false}
    if t.k == "str":
        let bytes = []
        while toks[tp].k == "str":
            for b in toks[tp].v:
                bytes.append(b)
            tp += 1
        let l = new_str(bytes)
        i_mov_sym(RAX, l)
        return {ty: arr(T_CHAR, len(bytes) + 1), lv: true}
    if t.k == "p" and t.v == "(":
        tp += 1
        let v = expr()
        expect(")")
        return v
    if t.k == "id":
        let name = t.v
        if (name in VA_NAMES) and name == "va_start":
            tp += 1
            expect("(")
            ld(assign())
            expect(",")
            ident()
            expect(")")
            i_mov_rr(RDX, RAX)
            rm_mem(false, 0xC7, 0, RDX, 0)
            b4(8 * cur_fn.vgp)
            rm_mem(false, 0xC7, 0, RDX, 4)
            b4(48 + 16 * cur_fn.vfp)
            i_lea(RAX, RBP, 16 + 8 * cur_fn.vst)
            i_st(RDX, 8, RAX, 8)
            i_lea(RAX, RBP, -184)
            i_st(RDX, 16, RAX, 8)
            return {ty: T_VOID, lv: false}
        if (name in VA_NAMES) and name == "va_arg":
            tp += 1
            expect("(")
            ld(assign())
            expect(",")
            let ty = type_name()
            expect(")")
            let fp = (ty.c == 2)
            let vm = 1
            let vlim = 0
            if ty.k == "struct":
                vm = (ty.sz + 7) // 8
                let scl = struct_classes(ty)
                if scl != nil:
                    vlim = 56 - 8 * vm
                    for c in scl:
                        if c == 2:
                            err("va_arg of a struct with floating point members is not supported")
            let lov = nl()
            let ldone = nl()
            i_mov_rr(RDX, RAX)
            i_ld(RCX, RDX, 4 if fp else 0, "d")
            rexop(false, 0, RCX, false)
            code.append(0x81)
            code.append(0xF9)
            b4(176 if fp else (vlim if ty.k == "struct" else 48))
            i_jcc("ae", lov)
            i_ld(RAX, RDX, 16, "q")
            i_alu("add", RAX, RCX)
            i_alu_ri("add", RCX, 16 if fp else 8 * vm)
            i_st(RDX, 4 if fp else 0, RCX, 4)
            i_jmp(ldone)
            lab(lov)
            i_ld(RAX, RDX, 8, "q")
            i_lea(RCX, RAX, 8 * vm)
            i_st(RDX, 8, RCX, 8)
            lab(ldone)
            return {ty: ty, lv: true}
        if (name in VA_NAMES) and name == "va_end":
            tp += 1
            expect("(")
            assign()
            expect(")")
            return {ty: T_VOID, lv: false}
        tp += 1
        let s = find(name)
        if s == nil:
            err("'" .. name .. "' is not declared")
        if s.kind == "local":
            last_lea_start = len(code)
            i_lea(RAX, RBP, s.off)
            last_lea_end = cpos()
            last_lea_off = s.off
            return {ty: s.ty, lv: 3}
        if s.kind == "global":
            i_mov_sym(RAX, s.label)
            return {ty: s.ty, lv: true}
        if s.kind == "vla":
            i_ld(RAX, RBP, s.off, "q")
            vla_last = s.szoff
            return {ty: s.ty, lv: true}
        if s.kind == "func":
            i_mov_sym(RAX, s.label)
            return {ty: s.ty, lv: true, label: s.label}
        if s.kind == "const":
            emit_lit(s.val, T_INT)
            return {ty: T_INT, lv: false}
        err("'" .. name .. "' is a type")
    err("unexpected '" .. to_string(t.v) .. "'")

# ===================================================================== initializers
# the number of elements of an initializer list of an array whose size is not written (tp is at the '{' or the string); tp is left unchanged
func init_count():
    let save = tp
    let n = 0
    if toks[tp].k == "str":
        while toks[tp].k == "str":
            n += len(toks[tp].v)
            tp += 1
        tp = save
        return n + 1
    expect("{")
    let depth = 0
    let i = 0
    let mx = 0
    let any = false
    while not (is_p("}") and depth == 0):
        if toks[tp].k == "eof":
            err("missing '}'")
        if is_p("{") or is_p("(") or is_p("["):
            if depth == 0 and is_p("[") and toks[tp + 1].k == "num" and toks[tp + 2].k == "p" and toks[tp + 2].v == "]":
                i = toks[tp + 1].v
                tp += 3
                any = true
                continue
            depth += 1
            any = true
        elif is_p("}") or is_p(")") or is_p("]"):
            depth -= 1
        elif is_p(",") and depth == 0:
            i += 1
            if i > mx:
                mx = i
            any = false
        elif depth == 0:
            any = true
        tp += 1
    if any:
        i += 1
        if i > mx:
            mx = i
    tp = save
    return mx

# one designator ('[index]' or '.member') and what follows it ('=' value, or more designators); returns nothing, calls fn(type, offset)
func desig_target(ty, base):
    if is_p("["):
        if ty.k != "arr":
            err("array designator for a non-array")
        tp += 1
        let i = const_int()
        expect("]")
        return [ty.b, base + i * ty.b.sz, i]
    expect(".")
    if ty.k != "struct":
        err("member designator for a non-struct")
    let name = ident()
    let k = 0
    while k < len(ty.mem) and ty.mem[k].name != name:
        k += 1
    if k >= len(ty.mem):
        err("no member '" .. name .. "'")
    return [ty.mem[k].ty, base + ty.mem[k].off, k]

# local: store the value of an initializer expression or list into the object at [rbp+off] (ty); the object is zeroed first by the caller
func init_local(ty, off):
    if ty.k == "arr":
        if toks[tp].k == "str" and ty.b.k == "char":
            let bytes = []
            while toks[tp].k == "str":
                for b in toks[tp].v:
                    bytes.append(b)
                tp += 1
            bytes.append(0)
            let n = ty.n if ty.n >= 0 else len(bytes)
            for i in range(imin(n, len(bytes))):
                rm_mem(false, 0xC6, 0, RBP, off + i)
                code.append(bytes[i])
            return len(bytes)
        expect("{")
        let i = 0
        while not is_p("}"):
            if is_p("["):
                let d = desig_target(ty, off)
                i = d[2]
                if ty.n >= 0 and i >= ty.n:
                    err("designator out of range")
                if is_p("[") or is_p("."):
                    init_desig_local(d[0], d[1])
                else:
                    expect("=")
                    init_local(d[0], d[1])
            else:
                if ty.n >= 0 and i >= ty.n:
                    err("too many initializers")
                init_local(ty.b, off + i * ty.b.sz)
            i += 1
            if not accept(","):
                break
        expect("}")
        return i
    if ty.k == "struct":
        if not is_p("{"):
            # struct = expression
            let v = ld(assign())
            i_mov_rr(RSI, RAX)
            i_lea(RDI, RBP, off)
            i_mov_ri(RCX, ty.sz)
            i_rep("movsb")
            return 0
        expect("{")
        let i = 0
        while not is_p("}"):
            if is_p("."):
                let d = desig_target(ty, off)
                i = d[2]
                if is_p("[") or is_p("."):
                    init_desig_local(d[0], d[1])
                else:
                    expect("=")
                    init_local(d[0], d[1])
            else:
                if i >= len(ty.mem):
                    err("too many initializers")
                let m = ty.mem[i]
                init_local(m.ty, off + m.off)
            i += 1
            if ty.union or not accept(","):
                accept(",")
                break
        expect("}")
        return i
    if accept("{"):
        init_local(ty, off)
        accept(",")
        expect("}")
        return 1
    let v = ld(assign())
    conv(v.ty, ty)
    if ty.k == "struct":
        err("bad initializer")
    i_st(RBP, off, RAX, ty.sz)
    return 1

# designators that continue: .a.b = v / [i].x = v
func init_desig_local(ty, off):
    let d = desig_target(ty, off)
    if is_p("[") or is_p("."):
        init_desig_local(d[0], d[1])
    else:
        expect("=")
        init_local(d[0], d[1])

func imin(a, b):
    return a if a < b else b

# ---- global data: the initializer is written at its place in dbytes (which grows as needed), so designators may come in any order
func dext(n):
    while len(dbytes) < n:
        dbytes.append(0)

func dput(pos, v, size):
    dext(pos + size)
    if v < 0 and size < 8:
        v += 1 << (size * 8)
    for i in range(size):
        dbytes[pos + i] = (v >> (8 * i)) & 255

func init_data_top(ty):
    let start = len(dbytes)
    init_data(ty, start)
    dext(start + imax(ty.sz, 1))

func init_desig_data(ty, pos):
    let d = desig_target(ty, pos)
    if is_p("[") or is_p("."):
        init_desig_data(d[0], d[1])
    else:
        expect("=")
        init_data(d[0], d[1])

func init_data(ty, pos):
    if ty.k == "arr":
        if toks[tp].k == "str" and ty.b.k == "char":
            let bytes = []
            while toks[tp].k == "str":
                for b in toks[tp].v:
                    bytes.append(b)
                tp += 1
            bytes.append(0)
            let n = ty.n if ty.n >= 0 else len(bytes)
            for i in range(n):
                dput(pos + i, bytes[i] if i < len(bytes) else 0, 1)
            if ty.n < 0:
                ty.n = n
                ty.sz = n
            return nil
        expect("{")
        let i = 0
        let mx = 0
        while not is_p("}"):
            if is_p("["):
                let d = desig_target(ty, pos)
                i = d[2]
                if is_p("[") or is_p("."):
                    init_desig_data(d[0], d[1])
                else:
                    expect("=")
                    init_data(d[0], d[1])
            else:
                if ty.n >= 0 and i >= ty.n:
                    err("too many initializers")
                init_data(ty.b, pos + i * ty.b.sz)
            i += 1
            if i > mx:
                mx = i
            if not accept(","):
                break
        expect("}")
        if ty.n < 0:
            ty.n = mx
            ty.sz = mx * ty.b.sz
        dext(pos + ty.sz)
        return nil
    if ty.k == "struct":
        expect("{")
        let i = 0
        while not is_p("}"):
            if is_p("."):
                let d = desig_target(ty, pos)
                i = d[2]
                if is_p("[") or is_p("."):
                    init_desig_data(d[0], d[1])
                else:
                    expect("=")
                    init_data(d[0], d[1])
            else:
                if i >= len(ty.mem):
                    err("too many initializers")
                let m = ty.mem[i]
                init_data(m.ty, pos + m.off)
            i += 1
            if ty.union or not accept(","):
                accept(",")
                break
        expect("}")
        dext(pos + ty.sz)
        return nil
    if accept("{"):
        init_data(ty, pos)
        accept(",")
        expect("}")
        return nil
    if (ty.c == 2):
        let neg = accept("-")
        let ft = toks[tp]
        tp += 1
        let fv = 0.0
        if ft.k == "flt":
            fv = ft.v
        elif ft.k == "num":
            fv = to_float(ft.v)
        else:
            err("a floating initializer must be a constant")
        if neg:
            fv = -fv
        if ty.k == "double":
            dput(pos, f64_bits(fv), 8)
        else:
            dput(pos, f32_bits(fv), 4)
        return nil
    let v = const_expr()
    if type(v) == "table":
        dfix.append([pos, v.lbl, v.off])
        dext(pos + 8)
        return nil
    dput(pos, v, ty.sz)
    return nil

# ===================================================================== statements
func block_items():
    push_scope()
    while not is_p("}"):
        if toks[tp].k == "eof":
            err("missing '}'")
        statement()
    expect("}")
    let sc = scopes[len(scopes) - 1]
    if has(sc, "$vla"):
        i_ld(RSP, RBP, sc["$vla"], "q")
    pop_scope()

func local_decl():
    if is_id("_Static_assert"):
        static_assert()
        return nil
    let ds = declspec()
    let base = ds[0]
    let storage = ds[1]
    if accept(";"):
        return nil
    while true:
        let d = declarator(base)
        if d.name == nil:
            err("a declaration needs a name")
        if storage == "typedef":
            declare(d.name, {kind: "typedef", ty: d.ty})
        elif d.ty.k == "func":
            declare(d.name, {kind: "func", label: "f_" .. d.name, ty: d.ty})
        elif storage == "extern":
            declare(d.name, {kind: "global", label: "g_" .. d.name, ty: d.ty})
        elif storage == "static":
            nstr += 1
            let label = "g_" .. cur_fn.name .. "_" .. d.name .. "_" .. to_string(nstr)
            dlabel(label, imax(d.ty.al, 1))
            lsyms[label] = true
            declare(d.name, {kind: "global", label: label, ty: d.ty})
            if accept("="):
                init_data_top(d.ty)
            else:
                dzero(imax(d.ty.sz, 1))
        elif d.ty.k == "arr" and d.ty.n == -4:
            # variable length array: the space is taken from the stack here, the pointer and the size live in the frame
            let sc = scopes[len(scopes) - 1]
            if not has(sc, "$vla"):
                let sv = alloc(8, 8)
                i_st(RBP, sv, RSP, 8)
                sc["$vla"] = sv
            let after = tp
            tp = d.ty.vtp
            ld(expr())
            tp = after
            let esz = d.ty.b.sz
            if esz != 1:
                i_imul_ri(RAX, RAX, esz)
            let szs = alloc(8, 8)
            i_st(RBP, szs, RAX, 8)
            i_alu_ri("add", RAX, 15)
            i_alu_ri("and", RAX, -16)
            i_alu("sub", RSP, RAX)
            let ps = alloc(8, 8)
            i_st(RBP, ps, RSP, 8)
            declare(d.name, {kind: "vla", off: ps, szoff: szs, ty: arr(d.ty.b, 0)})
        else:
            let ty = d.ty
            let init_here = is_p("=")
            if init_here and ty.k == "arr" and ty.n < 0:
                # the size comes from the initializer
                tp += 1
                ty = arr(ty.b, init_count())
                tp -= 1
            let off = alloc(imax(ty.sz, 1), ty.al)
            declare(d.name, {kind: "local", off: off, ty: ty})
            if accept("="):
                if ty.k == "arr" or ty.k == "struct":
                    if is_p("{") or toks[tp].k == "str":
                        i_lea(RDI, RBP, off)
                        i_zero_eax()
                        i_mov_ri(RCX, ty.sz)
                        i_rep("stosb")
                    init_local(ty, off)
                else:
                    init_local(ty, off)
        if not accept(","):
            break
    expect(";")

const STMT_KW = {"asm": 1, "__asm__": 1, "__asm": 1, "if": 1, "while": 1, "do": 1, "for": 1, "return": 1, "break": 1, "continue": 1, "goto": 1, "switch": 1, "case": 1, "default": 1}

func statement():
    let t = toks[tp]
    if t.k == "p":
        if t.v == "{":
            tp += 1
            block_items()
            return nil
        if t.v == ";":
            tp += 1
            return nil
    if t.k == "id":
        let v = t.v
        let kw = v in STMT_KW
        if kw and (v == "asm" or v == "__asm__" or v == "__asm"):
            tp += 1
            inline_asm()
            return nil
        if kw and v == "if":
            tp += 1
            expect("(")
            ld(expr())
            expect(")")
            let lelse = nl()
            i_jz(lelse)
            statement()
            if is_id("else"):
                tp += 1
                let lend = nl()
                i_jmp(lend)
                lab(lelse)
                statement()
                lab(lend)
            else:
                lab(lelse)
            return nil
        if kw and v == "while":
            tp += 1
            let ltop = nl()
            let lend = nl()
            lab(ltop)
            expect("(")
            ld(expr())
            expect(")")
            i_jz(lend)
            brk_l.append(lend)
            cnt_l.append(ltop)
            statement()
            brk_l.pop()
            cnt_l.pop()
            i_jmp(ltop)
            lab(lend)
            return nil
        if kw and v == "do":
            tp += 1
            let ltop = nl()
            let lcont = nl()
            let lend = nl()
            lab(ltop)
            brk_l.append(lend)
            cnt_l.append(lcont)
            statement()
            brk_l.pop()
            cnt_l.pop()
            lab(lcont)
            if not is_id("while"):
                err("expected 'while'")
            tp += 1
            expect("(")
            ld(expr())
            expect(")")
            expect(";")
            i_jnz(ltop)
            lab(lend)
            return nil
        if kw and v == "for":
            tp += 1
            expect("(")
            push_scope()
            if not is_p(";"):
                if is_type_start():
                    local_decl()
                else:
                    ld(expr())
                    expect(";")
            else:
                tp += 1
            # layout:  test: cond / jz end / jmp body;  step: step / jmp test;  body: ... / jmp step;  end
            let ltest = nl()
            let lstep = nl()
            let lbody = nl()
            let lend = nl()
            lab(ltest)
            if not is_p(";"):
                ld(expr())
                i_jz(lend)
            expect(";")
            i_jmp(lbody)
            lab(lstep)
            if not is_p(")"):
                ld(expr())
            i_jmp(ltest)
            expect(")")
            lab(lbody)
            brk_l.append(lend)
            cnt_l.append(lstep)
            statement()
            brk_l.pop()
            cnt_l.pop()
            i_jmp(lstep)
            lab(lend)
            pop_scope()
            return nil
        if kw and v == "return":
            tp += 1
            if not is_p(";"):
                let r = ld(expr())
                if cur_fn.ret.k == "struct":
                    let rs = cur_fn.ret
                    if rs.sz > 16:
                        i_mov_rr(RSI, RAX)
                        i_ld(RDI, RBP, cur_fn.hret, "q")
                        i_mov_ri(RCX, rs.sz)
                        i_rep("movsb")
                        i_ld(RAX, RBP, cur_fn.hret, "q")
                    else:
                        i_mov_rr(RCX, RAX)
                        let ri = 0
                        let rx = 0
                        let cls = struct_classes(rs)
                        for j in range(len(cls)):
                            if cls[j] == 2:
                                code.append(0xF2)
                                rm_mem(false, 0x0F10, rx, RCX, 8 * j)
                                rx += 1
                            else:
                                i_ld(RAX if ri == 0 else RDX, RCX, 8 * j, "q")
                                ri += 1
                conv(r.ty, cur_fn.ret)
                if (cur_fn.ret.c == 2):
                    to_x(0, RAX, cur_fn.ret.k == "double")
            expect(";")
            i_jmp(cur_fn.lret)
            return nil
        if kw and v == "break":
            tp += 1
            expect(";")
            if len(brk_l) == 0:
                err("break outside a loop or switch")
            i_jmp(brk_l[len(brk_l) - 1])
            return nil
        if kw and v == "continue":
            tp += 1
            expect(";")
            if len(cnt_l) == 0:
                err("continue outside a loop")
            i_jmp(cnt_l[len(cnt_l) - 1])
            return nil
        if kw and v == "goto":
            tp += 1
            let name = ident()
            expect(";")
            i_jmp(goto_label(name))
            return nil
        if kw and v == "switch":
            tp += 1
            expect("(")
            ld(expr())
            expect(")")
            let slot = alloc(8, 8)
            i_st(RBP, slot, RAX, 8)
            let ltest = nl()
            let lend = nl()
            i_jmp(ltest)
            let sw = {cases: [], dflt: nil}
            case_l.append(sw)
            brk_l.append(lend)
            statement()
            brk_l.pop()
            case_l.pop()
            i_jmp(lend)
            lab(ltest)
            i_ld(RAX, RBP, slot, "q")
            for c in sw.cases:
                i_alu_ri("cmp", RAX, c[0])
                i_jcc("e", c[1])
            i_jmp(sw.dflt if sw.dflt != nil else lend)
            lab(lend)
            return nil
        if kw and v == "case":
            tp += 1
            let val = const_int()
            expect(":")
            if len(case_l) == 0:
                err("case outside a switch")
            let l = nl()
            case_l[len(case_l) - 1].cases.append([val, l])
            lab(l)
            statement()
            return nil
        if kw and v == "default":
            tp += 1
            expect(":")
            if len(case_l) == 0:
                err("default outside a switch")
            let l = nl()
            case_l[len(case_l) - 1].dflt = l
            lab(l)
            statement()
            return nil
        let pk = toks[tp + 1]
        if pk.k == "p" and pk.v == ":" and not (v in TYPE_SET):
            tp += 2
            lab(goto_label(v))
            statement()
            return nil
        if is_type_start():
            local_decl()
            return nil
    ld(expr())
    expect(";")

# ---- inline assembly: asm [volatile] ("template" : outputs : inputs : clobbers);
# The template is Intel syntax (NASM style, assembled by the Sprint assembler module through opts.asm), `;` separates instructions, %0 %1 .. name the operands
# (the register of the operand's size), %[name] too, %% is a percent sign.  Constraints: r a c d S D (registers), m (memory: [reg]), i (constant), g, a digit
# (the same register as that operand); = and + mark outputs.
const REGS64 = ["rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15"]
const REGS32 = ["eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi", "r8d", "r9d", "r10d", "r11d", "r12d", "r13d", "r14d", "r15d"]
const REGS16 = ["ax", "cx", "dx", "bx", "sp", "bp", "si", "di", "r8w", "r9w", "r10w", "r11w", "r12w", "r13w", "r14w", "r15w"]
const REGS8 = ["al", "cl", "dl", "bl", "spl", "bpl", "sil", "dil", "r8b", "r9b", "r10b", "r11b", "r12b", "r13b", "r14b", "r15b"]

func asm_regname(r, sz):
    if sz >= 8:
        return REGS64[r]
    if sz == 4:
        return REGS32[r]
    if sz == 2:
        return REGS16[r]
    return REGS8[r]

func asm_string():
    if toks[tp].k != "str":
        err("a string literal is expected")
    let bytes = []
    while toks[tp].k == "str":
        for b in toks[tp].v:
            bytes.append(b)
        tp += 1
    return cps(bytes)

func inline_asm():
    if asm_fn == nil:
        err("inline assembly needs the assembler: compile with lpcc/tools/lpcc_asm.sp (or pass opts.asm)")
    while is_id("volatile") or is_id("__volatile__") or is_id("inline") or is_id("__inline__"):
        tp += 1
    expect("(")
    let tmpl = asm_string()
    let outs = []
    let ins = []
    let clob = []
    let sect = 0
    while accept(":"):
        sect += 1
        while not is_p(":") and not is_p(")"):
            if sect == 3:
                clob.append(asm_string())
            else:
                let nm = nil
                if accept("["):
                    nm = ident()
                    expect("]")
                let con = asm_string()
                expect("(")
                let op = {name: nm, con: con, out: sect == 1, ty: nil, reg: -1, off: 0}
                if sect == 1:
                    let v = assign()
                    if not v.lv or v.lv == 2:
                        err("an asm output must be a plain lvalue")
                    i_push(RAX)
                    op.ty = v.ty
                    outs.append(op)
                else:
                    if con.contains("i") and not con.contains("r") and not con.contains("g"):
                        op.imm = const_int()
                        op.ty = T_LONG
                    else:
                        let v = ld(assign())
                        i_push(RAX)
                        op.ty = v.ty
                    ins.append(op)
                expect(")")
            if not accept(","):
                break
    expect(")")
    expect(";")
    let ops = []
    for o in outs:
        ops.append(o)
    for o in ins:
        ops.append(o)
    # registers: fixed letters first, then a pool that avoids every fixed or clobbered register
    let fixed = {"a": 0, "c": 1, "d": 2, "S": 6, "D": 7}
    let used = {11: 1, 4: 1, 5: 1}
    for c in clob:
        let k = REGS64.index_of(c)
        if k >= 0:
            used[k] = 1
    for o in ops:
        o.mem = o.con.contains("m") and not o.con.contains("r") and not o.con.contains("g")
        for ch in [c for c in o.con]:
            if has(fixed, ch):
                o.reg = fixed[ch]
                used[o.reg] = 1
    let pool = [8, 9, 10, 6, 7, 1, 2, 0]
    for o in ops:
        if o.reg < 0 and not has(o, "imm") and not (o.con.slice(0, 1) >= "0" and o.con.slice(0, 1) <= "9"):
            let pick = -1
            for r in pool:
                if pick < 0 and not has(used, r):
                    pick = r
            if pick < 0:
                err("asm: out of registers")
            o.reg = pick
            used[pick] = 1
    for o in ops:
        if o.con.slice(0, 1) >= "0" and o.con.slice(0, 1) <= "9":
            o.reg = ops[to_int(o.con.slice(0, 1))].reg
    # callee-saved registers the template may clobber are saved around it
    let saved = []
    for r in [3, 12, 13, 14, 15]:
        let nm = REGS64[r]
        if clob.contains(nm):
            saved.append(r)
    let n = len(ops)
    # stack: operands in order, the last on top
    for i in range(n):
        ops[i].off = 8 * (n - 1 - i)
    for r in saved:
        i_push(r)
    let sh = 8 * len(saved)
    for o in ops:
        if o.out:
            if o.mem:
                i_ld(o.reg, RSP, o.off + sh, "q")
            elif o.con.contains("+") or (not o.con.contains("=")):
                i_ld(R11, RSP, o.off + sh, "q")
                load_ty(o.ty, o.reg, R11, 0)
        elif has(o, "imm"):
            pass
        else:
            if o.mem:
                i_ld(o.reg, RSP, o.off + sh, "q")
            else:
                i_ld(o.reg, RSP, o.off + sh, "q")
    # the text
    let text = ""
    let k = 0
    let nmap = {}
    for i in range(n):
        if ops[i].name != nil:
            nmap[ops[i].name] = i
    while k < len(tmpl):
        let ch = tmpl.slice(k, k + 1)
        if ch == "%":
            let nx = tmpl.slice(k + 1, k + 2)
            if nx == "%":
                text = text .. "%"
                k += 2
                continue
            let idx = -1
            if nx == "[":
                let e = tmpl.find("]", k)
                idx = nmap[tmpl.slice(k + 2, e)]
                k = e + 1
            else:
                idx = to_int(nx)
                k += 2
            let o = ops[idx]
            if has(o, "imm"):
                text = text .. to_string(o.imm)
            elif o.mem:
                text = text .. "[" .. REGS64[o.reg] .. "]"
            else:
                text = text .. asm_regname(o.reg, o.ty.sz if o.ty.k != "ptr" else 8)
        elif ch == ";":
            text = text .. "\n"
            k += 1
        else:
            text = text .. ch
            k += 1
    let bytes = asm_fn(text)
    for b in bytes:
        code.append(b)
    for o in ops:
        if o.out and not o.mem:
            i_ld(R11, RSP, o.off + sh, "q")
            i_st(R11, 0, o.reg, o.ty.sz if o.ty.k != "ptr" else 8)
    let q = len(saved) - 1
    while q >= 0:
        i_pop(saved[q])
        q -= 1
    i_alu_ri("add", RSP, 8 * n)

# ===================================================================== top level
func function_body(name, ft, pnames, storage):
    cur_fn = {name: name, ret: ft.ret, params: ft.params, lret: nl()}
    gotos = {}
    frame = 8
    push_scope()
    syms["f_" .. name] = ["t", cpos()]
    if storage == "static":
        lsyms["f_" .. name] = true
    i_push(RBP)
    i_mov_rr(RBP, RSP)
    code.append(0x48)                      # sub rsp, imm32 (the frame size is patched in below)
    code.append(0x81)
    code.append(0xEC)
    let patch = len(code)
    b4(0)
    # [rbp-8] keeps the stack pointer across a call (calls realign it to 16 bytes)
    frame = 8
    let hid = 1 if (ft.ret.k == "struct" and ft.ret.sz > 16) else 0
    let plan = abi_plan(ft.params, hid)
    cur_fn.vgp = plan.ni
    cur_fn.vfp = plan.nx
    cur_fn.vst = plan.ns
    if ft.va:
        # register save area (System V): six integer registers, then eight xmm registers of 16 bytes
        frame = 184
        for j in range(6):
            i_st(RBP, -184 + 8 * j, ARG_REGS[j], 8)
        for j in range(8):
            code.append(0xF2)
            rm_mem(false, 0x0F11, j, RBP, -136 + 16 * j)
    if hid == 1:
        cur_fn.hret = alloc(8, 8)
        i_st(RBP, cur_fn.hret, RDI, 8)
    for i in range(len(ft.params)):
        let it = plan.items[i]
        let off = 0
        if it.mem:
            off = 16 + 8 * it.soff
        else:
            off = alloc(8 * it.m, 8)
            for j in range(len(it.regs)):
                let r = it.regs[j]
                if r[0] == 1:
                    code.append(0xF2)
                    rm_mem(false, 0x0F11, r[1], RBP, off + 8 * j)
                else:
                    i_st(RBP, off + 8 * j, ARG_REGS[r[1]], 8)
        if pnames[i] != nil:
            declare(pnames[i], {kind: "local", off: off, ty: ft.params[i]})
    brk_l = []
    cnt_l = []
    case_l = []
    expect("{")
    block_items()
    pop_scope()
    if name == "main":
        i_zero_eax()
    lab(cur_fn.lret)
    i_mov_rr(RSP, RBP)
    i_pop(RBP)
    i_ret()
    let fsz = align_up(frame, 16)
    code[patch] = fsz & 255
    code[patch + 1] = (fsz >> 8) & 255
    code[patch + 2] = (fsz >> 16) & 255
    code[patch + 3] = (fsz >> 24) & 255
    cur_fn = nil
    end_function()

func external_decl():
    if is_id("_Static_assert"):
        static_assert()
        return nil
    let ds = declspec()
    let base = ds[0]
    let storage = ds[1]
    if accept(";"):
        return nil
    while true:
        let d = declarator(base)
        if d.name == nil:
            err("a declaration needs a name")
        if storage == "typedef":
            declare(d.name, {kind: "typedef", ty: d.ty})
        elif d.ty.k == "func":
            let prev = find(d.name)
            declare(d.name, {kind: "func", label: "f_" .. d.name, ty: d.ty})
            if is_p("{"):
                function_body(d.name, d.ty, d.ty.pnames, storage)
                return nil
        else:
            let label = "g_" .. d.name
            let ty = d.ty
            if storage == "extern":
                declare(d.name, {kind: "global", label: label, ty: ty})
            else:
                dlabel(label, imax(ty.al, 1))
                if storage == "static":
                    lsyms[label] = true
                declare(d.name, {kind: "global", label: label, ty: ty})
                if accept("="):
                    init_data_top(ty)
                    declare(d.name, {kind: "global", label: label, ty: ty})
                else:
                    if ty.k == "arr" and ty.n < 0:
                        err("array size missing")
                    dzero(imax(ty.sz, 1))
        if not accept(","):
            break
    expect(";")

# ===================================================================== built-in C library (compiled together with the program)
const PRELUDE_HEAD = """typedef unsigned long size_t;
typedef long ssize_t;
typedef long intptr_t;
typedef unsigned long uintptr_t;
typedef long va_list[3];
typedef int bool;
#define NULL ((void *)0)
#define EOF (-1)
#define true 1
#define false 0
#define INT_MAX 2147483647
#define INT_MIN (-2147483647 - 1)
#define UINT_MAX 4294967295u
#define LONG_MAX 9223372036854775807
#define CHAR_BIT 8
long __syscall(long n, long a, long b, long c);
void exit(int c);
long write(int fd, const void *buf, size_t n);
long read(int fd, void *buf, size_t n);
size_t strlen(const char *s);
int putchar(int c);
int puts(const char *s);
int getchar(void);
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *x, const void *y, size_t n);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strcpy(char *d, const char *s);
char *strcat(char *d, const char *s);
char *strchr(const char *s, int c);
int abs(int x);
int isdigit(int c);
int isspace(int c);
int atoi(const char *s);
void *malloc(size_t n);
void free(void *p);
void *calloc(size_t a, size_t b);
static int __put_num(unsigned long v, int base, int width, int zero, int neg, int upper);
int vprintf(const char *fmt, va_list ap);
int printf(const char *fmt, ...);
"""

# the library, one chunk per function: "//@ name : dependencies" before each; only the chunks the program uses (directly or through another chunk) are compiled
const PRELUDE_LIB = """
//@ exit : 
void exit(int c) { __syscall(60, c, 0, 0); for (;;) ; }
//@ write : 
long write(int fd, const void *buf, size_t n) { return __syscall(1, fd, (long)buf, n); }
//@ read : 
long read(int fd, void *buf, size_t n) { return __syscall(0, fd, (long)buf, n); }
//@ strlen : 
size_t strlen(const char *s) { const char *p = s; while (*p) p++; return p - s; }
//@ putchar : write
int putchar(int c) { char ch = c; write(1, &ch, 1); return c; }
//@ puts : write strlen putchar
int puts(const char *s) { write(1, s, strlen(s)); putchar(10); return 0; }
//@ getchar : read
int getchar(void) { char c; if (read(0, &c, 1) != 1) return -1; return (unsigned char)c; }
//@ memcpy : 
void *memcpy(void *d, const void *s, size_t n) { char *a = d; const char *b = s; while (n--) *a++ = *b++; return d; }
//@ memmove : 
void *memmove(void *d, const void *s, size_t n) {
    char *a = d; const char *b = s;
    if (a < b) { while (n--) *a++ = *b++; } else { a += n; b += n; while (n--) *--a = *--b; }
    return d;
}
//@ memset : 
void *memset(void *d, int c, size_t n) { char *a = d; while (n--) *a++ = c; return d; }
//@ memcmp : 
int memcmp(const void *x, const void *y, size_t n) {
    const unsigned char *a = x, *b = y;
    while (n--) { if (*a != *b) return *a - *b; a++; b++; }
    return 0;
}
//@ strcmp : 
int strcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
//@ strncmp : 
int strncmp(const char *a, const char *b, size_t n) {
    while (n && *a && *a == *b) { a++; b++; n--; }
    if (n == 0) return 0;
    return (unsigned char)*a - (unsigned char)*b;
}
//@ strcpy : 
char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)) ; return r; }
//@ strcat : strcpy strlen
char *strcat(char *d, const char *s) { strcpy(d + strlen(d), s); return d; }
//@ strchr : 
char *strchr(const char *s, int c) { while (*s) { if (*s == (char)c) return (char *)s; s++; } return c == 0 ? (char *)s : 0; }
//@ abs : 
int abs(int x) { return x < 0 ? -x : x; }
//@ isdigit : 
int isdigit(int c) { return c >= '0' && c <= '9'; }
//@ isspace : 
int isspace(int c) { return c == ' ' || (c >= 9 && c <= 13); }
//@ atoi : isspace isdigit
int atoi(const char *s) {
    int n = 0, neg = 0;
    while (isspace(*s)) s++;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    while (isdigit(*s)) { n = n * 10 + (*s - '0'); s++; }
    return neg ? -n : n;
}
//@ malloc : 
static char *__brk_cur;
static char *__brk_end;
void *malloc(size_t n) {
    if (__brk_cur == 0) { __brk_cur = (char *)__syscall(12, 0, 0, 0); __brk_end = __brk_cur; }
    n = (n + 15) & ~15;
    if (__brk_cur + n > __brk_end) {
        size_t grow = (n + 65535) & ~65535;
        __brk_end = (char *)__syscall(12, (long)(__brk_end + grow), 0, 0);
    }
    char *p = __brk_cur;
    __brk_cur += n;
    return p;
}
//@ free : 
void free(void *p) { }
//@ calloc : malloc memset
void *calloc(size_t a, size_t b) { char *p = malloc(a * b); memset(p, 0, a * b); return p; }
//@ __put_num : putchar
static int __put_num(unsigned long v, int base, int width, int zero, int neg, int upper) {
    char buf[24];
    int n = 0, count = 0;
    if (v == 0) buf[n++] = '0';
    while (v) { int d = v % base; buf[n++] = d < 10 ? '0' + d : (upper ? 'A' : 'a') + d - 10; v /= base; }
    if (neg) buf[n++] = '-';
    while (width > n) { putchar(zero ? '0' : ' '); width--; count++; }
    while (n) { putchar(buf[--n]); count++; }
    return count;
}
//@ __put_dbl : putchar
static int __dbl_digits(char *out, double v, int prec, int trim) {
    char ib[24];
    int n = 0, ni = 0, i;
    if (prec > 17) prec = 17;
    double r = 0.5;
    for (i = 0; i < prec; i++) r /= 10;
    v += r;
    unsigned long ip = (unsigned long)v;
    double fp = v - (double)ip;
    if (ip == 0) ib[ni++] = '0';
    while (ip) { ib[ni++] = '0' + ip % 10; ip /= 10; }
    while (ni) out[n++] = ib[--ni];
    if (prec > 0) {
        char fb[20];
        int nf = 0;
        for (i = 0; i < prec; i++) { fp *= 10; int d = (int)fp; fb[nf++] = '0' + d; fp -= d; }
        if (trim) while (nf > 0 && fb[nf - 1] == '0') nf--;
        if (nf > 0) { out[n++] = '.'; for (i = 0; i < nf; i++) out[n++] = fb[i]; }
    }
    return n;
}
static int __dbl_exp(char *out, double v, int prec, int trim, int upper) {
    int n = 0, i, x = 0;
    double t = v;
    if (t != 0) { while (t >= 10) { t /= 10; x++; } while (t < 1) { t *= 10; x--; } }
    double r = 0.5;
    for (i = 0; i < prec; i++) r /= 10;
    t += r;
    if (t >= 10) { t /= 10; x++; }
    int d = (int)t;
    out[n++] = '0' + d;
    t -= d;
    if (prec > 0) {
        char fb[20];
        int nf = 0;
        for (i = 0; i < prec && i < 17; i++) { t *= 10; d = (int)t; fb[nf++] = '0' + d; t -= d; }
        if (trim) while (nf > 0 && fb[nf - 1] == '0') nf--;
        if (nf > 0) { out[n++] = '.'; for (i = 0; i < nf; i++) out[n++] = fb[i]; }
    }
    out[n++] = upper ? 'E' : 'e';
    out[n++] = x < 0 ? '-' : '+';
    if (x < 0) x = -x;
    if (x >= 100) out[n++] = '0' + x / 100;
    out[n++] = '0' + (x / 10) % 10;
    out[n++] = '0' + x % 10;
    return n;
}
static int __put_dbl(double v, int prec, int width, int zero, int conv) {
    char out[400];
    int n = 0, i, count = 0, upper = 0;
    if (conv == 'E' || conv == 'G' || conv == 'F') { upper = 1; conv += 32; }
    if (prec < 0) prec = 6;
    if (v < 0) { out[n++] = '-'; v = -v; }
    if (v != v) { out[n++] = 'n'; out[n++] = 'a'; out[n++] = 'n'; zero = 0; }
    else if (v > 1.7976931348623157e308) { out[n++] = 'i'; out[n++] = 'n'; out[n++] = 'f'; zero = 0; }
    else if (conv == 'f') n += __dbl_digits(out + n, v, prec, 0);
    else if (conv == 'e') n += __dbl_exp(out + n, v, prec, 0, upper);
    else {
        int x = 0;
        double t = v;
        if (prec == 0) prec = 1;
        if (t != 0) { while (t >= 10) { t /= 10; x++; } while (t < 1) { t *= 10; x--; } }
        double rr = t;
        for (i = 1; i < prec; i++) rr *= 10;
        rr = (double)(unsigned long)(rr + 0.5);
        double lim = 1;
        for (i = 0; i < prec; i++) lim *= 10;
        if (rr >= lim) x++;
        if (x < -4 || x >= prec) n += __dbl_exp(out + n, v, prec - 1, 1, upper);
        else n += __dbl_digits(out + n, v, prec - 1 - x, 1);
    }
    int sign = out[0] == '-';
    if (zero && sign) { putchar('-'); count++; width--; for (i = 0; i + 1 < n; i++) out[i] = out[i + 1]; n--; }
    while (width > n) { putchar(zero ? '0' : ' '); width--; count++; }
    for (i = 0; i < n; i++) { putchar(out[i]); count++; }
    return count;
}
//@ vprintf : __put_num __put_dbl putchar strlen write isdigit
int vprintf(const char *fmt, va_list ap) {
    int count = 0;
    while (*fmt) {
        if (*fmt != '%') { putchar(*fmt++); count++; continue; }
        fmt++;
        int zero = 0, width = 0, lng = 0;
        if (*fmt == '0') { zero = 1; fmt++; }
        while (isdigit(*fmt)) { width = width * 10 + (*fmt - '0'); fmt++; }
        int prec = -1;
        if (*fmt == '.') { fmt++; prec = 0; while (isdigit(*fmt)) { prec = prec * 10 + (*fmt - '0'); fmt++; } }
        while (*fmt == 'l' || *fmt == 'z' || *fmt == 'L') { lng = 1; fmt++; }
        char c = *fmt++;
        if (c == 'f' || c == 'g' || c == 'F' || c == 'e' || c == 'E' || c == 'G') {
            double d = va_arg(ap, double);
            count += __put_dbl(d, prec, width, zero, c);
        } else if (c == 'd' || c == 'i') {
            long v = lng ? va_arg(ap, long) : va_arg(ap, int);
            count += __put_num(v < 0 ? -v : v, 10, width, zero, v < 0, 0);
        } else if (c == 'u') {
            unsigned long v = lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned int);
            count += __put_num(v, 10, width, zero, 0, 0);
        } else if (c == 'x' || c == 'X') {
            unsigned long v = lng ? va_arg(ap, unsigned long) : va_arg(ap, unsigned int);
            count += __put_num(v, 16, width, zero, 0, c == 'X');
        } else if (c == 'p') {
            unsigned long v = va_arg(ap, unsigned long);
            putchar('0'); putchar('x'); count += 2 + __put_num(v, 16, 0, 0, 0, 0);
        } else if (c == 'c') {
            putchar(va_arg(ap, int)); count++;
        } else if (c == 's') {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            int len = strlen(s);
            while (width > len) { putchar(' '); width--; count++; }
            write(1, s, len); count += len;
        } else if (c == '%') {
            putchar('%'); count++;
        } else if (c == 0) {
            break;
        } else { putchar('%'); putchar(c); count += 2; }
    }
    return count;
}
//@ printf : vprintf
int printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    return vprintf(fmt, ap);
}
"""

# ===================================================================== driver
func reset():
    toks = []
    tp = 0
    code = []
    labpos = []
    fixl = []
    fixs = []
    syms = {}
    dbytes = []
    sbytes = []
    dfix = []
    gotos = {}
    lbl = 0
    scopes = [{}]
    tags = {}
    frame = 0
    cur_fn = nil
    nstr = 0
    cx_mode = false
    cbase = 0
    cchunks = []
    cstarts = []
    macros = {__LINE__: {params: nil, body: [], va: false, special: 1}, __FILE__: {params: nil, body: [], va: false, special: 2}}
    lsyms = {}

func compile_unit(src):
    toks = preprocess(lex(src))
    tp = 0
    while toks[tp].k != "eof":
        external_decl()

# the built-in library is compiled per function: only what the program names (and what that needs) is generated
func compile_lib(user):
    let chunks = {}
    let order = []
    for part in PRELUDE_LIB.split("\n//@ "):
        let nl_ = part.find("\n")
        if nl_ < 0:
            continue
        let hdr = part.slice(0, nl_)
        let ci = hdr.find(" : ")
        let name = hdr.slice(0, ci)
        let deps = hdr.slice(ci + 3, len(hdr)).split(" ") if ci + 3 < len(hdr) else []
        chunks[name] = {deps: deps, src: part.slice(nl_ + 1, len(part)), done: false}
        order.append(name)
    let want = []
    let used = {}
    for t in user:
        if t.k == "id" and has(chunks, t.v):
            used[t.v] = true
    func need(n):
        if chunks[n].done:
            return nil
        chunks[n].done = true
        for d in chunks[n].deps:
            if d != "":
                need(d)
        want.append(n)
    for n in order:
        if has(used, n):
            need(n)
    for n in want:
        compile_unit(chunks[n].src)

# the program entry and the raw system call, written as machine code
func entry_code():
    syms["_start"] = ["t", cpos()]
    i_ld(RDI, RSP, 0, "q")
    i_lea(RSI, RSP, 8)
    i_call_sym("f_main")
    i_mov_rr(RDI, RAX)
    i_mov_ri(RAX, 60)
    i_syscall()
    syms["f___syscall"] = ["t", cpos()]
    i_mov_rr(RAX, RDI)
    i_mov_rr(RDI, RSI)
    i_mov_rr(RSI, RDX)
    i_mov_rr(RDX, RCX)
    i_syscall()
    i_ret()
    flush_code()

func le(v, n):
    let r = []
    for i in range(n):
        r.append((v >> (8 * i)) & 255)
    return r

# place the data after the code, resolve every reference, write the ELF image (one RWX segment at 0x400000)
func code_all():
    flush_code()
    let all = typed.u8(cbase)
    for i in range(len(cchunks)):
        all.set_from(cchunks[i], cstarts[i])
    return all

# place the data after the code, resolve every reference, write the ELF image (one RWX segment at 0x400000)
func link():
    let all = code_all()
    let base = 0x400000
    let hdr = 120
    let code_base = base + hdr
    let data_off = align_up(len(all), 16)
    let data_base = code_base + data_off
    let str_off = align_up(len(dbytes), 16)
    let str_base = data_base + str_off
    for f in fixs:
        if not has(syms, f[1]):
            fail("undefined symbol '" .. f[1] .. "'")
        let ent = syms[f[1]]
        let ad = sym_addr(ent, code_base, data_base, str_base)
        put32(all, f[0], ad - (code_base + f[0] + 4))
    for f in dfix:
        if not has(syms, f[1]):
            fail("undefined symbol '" .. f[1] .. "'")
        let ent = syms[f[1]]
        let ad = sym_addr(ent, code_base, data_base, str_base) + f[2]
        for k in range(8):
            dbytes[f[0] + k] = (ad >> (8 * k)) & 255
    let filesz = hdr + data_off + str_off + len(sbytes)
    let head = [0x7f, 0x45, 0x4c, 0x46, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0]
    for part in [le(2, 2), le(0x3e, 2), le(1, 4), le(code_base + syms["_start"][1], 8), le(64, 8), le(0, 8), le(0, 4), le(64, 2), le(56, 2), le(1, 2), le(64, 2), le(0, 2), le(0, 2),
                 le(1, 4), le(7, 4), le(0, 8), le(base, 8), le(base, 8), le(filesz, 8), le(filesz, 8), le(0x1000, 8)]:
        for b in part:
            head.append(b)
    let elf = typed.u8(filesz)
    elf.set_from(head, 0)
    elf.set_from(all, hdr)
    elf.set_from(dbytes, hdr + data_off)
    elf.set_from(sbytes, hdr + data_off + str_off)
    return elf

# ---- relocatable object (ELF64 .o) for linking with other objects and libraries (System V ABI, position independent)
func le8(v):
    return le(v, 8)

func pad_to(arr, n):
    while len(arr) % n != 0:
        arr.append(0)

func append_all(dst, src_):
    for b in src_:
        dst.append(b)

func link_obj():
    let all = code_all()
    let str_off = align_up(len(dbytes), 16)
    let data = []
    append_all(data, dbytes)
    pad_to(data, 16)
    append_all(data, sbytes)
    # symbols: 0 null, 1 .text, 2 .data, then locals, then globals (defined, undefined)
    let strtab = [0]
    let names = {}
    let symrecs = []         # [name offset, info, shndx, value]
    let symidx = {}
    func addname(nm):
        let o = len(strtab)
        append_all(strtab, str.to_bytes(nm))
        strtab.append(0)
        return o
    let order = []
    for k in syms:
        if k.starts_with("f_") or k.starts_with("g_"):
            order.append(k)
    order.sort()
    let nloc = 3
    for k in order:
        if has(lsyms, k):
            let ent = syms[k]
            symidx[k] = 3 + len(symrecs)
            symrecs.append([addname(k.slice(2, len(k))), 2 if ent[0] == "t" else 1, 1 if ent[0] == "t" else 2, ent[1]])
    nloc = 3 + len(symrecs)
    for k in order:
        if not has(lsyms, k):
            let ent = syms[k]
            symidx[k] = 3 + len(symrecs)
            symrecs.append([addname(k.slice(2, len(k))), 0x12 if ent[0] == "t" else 0x11, 1 if ent[0] == "t" else 2, ent[1]])
    func undef(k):
        if not has(symidx, k):
            symidx[k] = 3 + len(symrecs)
            symrecs.append([addname(k.slice(2, len(k))), 0x10, 0, 0])
    let rt = []              # relocations of .text: [offset, symbol, type, addend]
    for f in fixs:
        let nm = f[1]
        if has(syms, nm):
            let ent = syms[nm]
            if ent[0] == "t":
                put32(all, f[0], ent[1] - (f[0] + 4))
            else:
                rt.append([f[0], 2, 2, (ent[1] if ent[0] == "d" else str_off + ent[1]) - 4])
        else:
            undef(nm)
            if f[2] == 0:
                rt.append([f[0], symidx[nm], 4, -4])
            else:
                all[f[0] - 2] = 0x8B               # lea -> mov r, [rip + got]
                rt.append([f[0], symidx[nm], 42, -4])
    let rd = []
    for f in dfix:
        let nm = f[1]
        if has(syms, nm):
            let ent = syms[nm]
            if ent[0] == "t":
                rd.append([f[0], 1, 1, ent[1] + f[2]])
            else:
                rd.append([f[0], 2, 1, (ent[1] if ent[0] == "d" else str_off + ent[1]) + f[2]])
        else:
            undef(nm)
            rd.append([f[0], symidx[nm], 1, f[2]])
    let symtab = []
    for k in range(24):
        symtab.append(0)
    append_all(symtab, le(0, 4) + le(3, 1) + le(0, 1) + le(1, 2) + le8(0) + le8(0))
    append_all(symtab, le(0, 4) + le(3, 1) + le(0, 1) + le(2, 2) + le8(0) + le8(0))
    for r in symrecs:
        append_all(symtab, le(r[0], 4) + le(r[1], 1) + le(0, 1) + le(r[2], 2) + le8(r[3]) + le8(0))
    func relas(list_):
        let o = []
        for r in list_:
            append_all(o, le8(r[0]) + le8((r[1] << 32) | r[2]) + le8(r[3]))
        return o
    let rela_t = relas(rt)
    let rela_d = relas(rd)
    let shstr = [0]
    func shname(nm):
        let o = len(shstr)
        append_all(shstr, str.to_bytes(nm))
        shstr.append(0)
        return o
    let n_text = shname(".text")
    let n_data = shname(".data")
    let n_note = shname(".note.GNU-stack")
    let n_rt = shname(".rela.text")
    let n_rd = shname(".rela.data")
    let n_sym = shname(".symtab")
    let n_str = shname(".strtab")
    let n_shs = shname(".shstrtab")
    # file layout: the pieces are collected and copied into one byte buffer at the end
    let parts = []           # [offset, bytes]
    let pos = 64
    let offs = {}
    let sizes = {}
    func put_sec(nm, bytes, al):
        pos = align_up(pos, al)
        offs[nm] = pos
        sizes[nm] = len(bytes)
        parts.append([pos, bytes])
        pos += len(bytes)
    put_sec("text", all, 16)
    put_sec("data", data, 16)
    put_sec("rt", rela_t, 8)
    put_sec("rd", rela_d, 8)
    put_sec("sym", symtab, 8)
    put_sec("str", strtab, 1)
    put_sec("shs", shstr, 1)
    pos = align_up(pos, 8)
    let shoff = pos
    let shdrs = []
    func sh(name, ty, flags, nm, link, info, al, entsz):
        if nm == nil:
            for k in range(64):
                shdrs.append(0)
        else:
            append_all(shdrs, le(name, 4) + le(ty, 4) + le8(flags) + le8(0) + le8(offs[nm]) + le8(sizes[nm]) + le(link, 4) + le(info, 4) + le8(al) + le8(entsz))
    sh(0, 0, 0, nil, 0, 0, 0, 0)
    sh(n_text, 1, 6, "text", 0, 0, 16, 0)
    sh(n_data, 1, 3, "data", 0, 0, 16, 0)
    # .note.GNU-stack: empty, no flags (the stack stays non-executable)
    append_all(shdrs, le(n_note, 4) + le(1, 4) + le8(0) + le8(0) + le8(pos) + le8(0) + le(0, 4) + le(0, 4) + le8(1) + le8(0))
    sh(n_rt, 4, 0x40, "rt", 6, 1, 8, 24)
    sh(n_rd, 4, 0x40, "rd", 6, 2, 8, 24)
    sh(n_sym, 2, 0, "sym", 7, nloc, 8, 24)
    sh(n_str, 3, 0, "str", 0, 0, 1, 0)
    sh(n_shs, 3, 0, "shs", 0, 0, 1, 0)
    let hdr = [0x7f, 0x45, 0x4c, 0x46, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0]
    append_all(hdr, le(1, 2) + le(0x3e, 2) + le(1, 4) + le8(0) + le8(0) + le8(shoff) + le(0, 4) + le(64, 2) + le(0, 2) + le(0, 2) + le(64, 2) + le(9, 2) + le(8, 2))
    let out = typed.u8(shoff + len(shdrs))
    out.set_from(hdr, 0)
    for pr in parts:
        out.set_from(pr[1], pr[0])
    out.set_from(shdrs, shoff)
    return out

func sym_addr(ent, code_base, data_base, str_base):
    if ent[0] == "t":
        return code_base + ent[1]
    if ent[0] == "d":
        return data_base + ent[1]
    return str_base + ent[1]

func put32(arr, pos, v):
    arr[pos] = v & 255
    arr[pos + 1] = (v >> 8) & 255
    arr[pos + 2] = (v >> 16) & 255
    arr[pos + 3] = (v >> 24) & 255

# compile(source, name) -> {elf, size, code_size}: the program together with the built-in library
export func compile(src, name = "a.c", opts = {}):
    let t_start = time.monotonic()
    reset()
    inc_read = opts.read if has(opts, "read") else nil
    inc_dirs = opts.dirs if has(opts, "dirs") else [""]
    inc_depth = 0
    asm_fn = opts.asm if has(opts, "asm") else nil
    cur_file = name
    let obj = has(opts, "obj") and opts.obj
    if not obj:
        entry_code()
    compile_unit(PRELUDE_HEAD)
    let user = preprocess(lex(src))
    if not obj:
        compile_lib(user)
    toks = user
    tp = 0
    while toks[tp].k != "eof":
        external_decl()
    if not obj and not has(syms, "f_main"):
        fail("no main function")
    let t_front = time.monotonic()
    let csize = cpos()
    let elf = link_obj() if obj else link()
    return {elf: elf, size: len(elf), code_size: csize, asm: "", front_ms: (t_front - t_start) * 1000, link_ms: (time.monotonic() - t_front) * 1000}
