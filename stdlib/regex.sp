# regex: a small backtracking regular-expression engine over Unicode codepoints.
# Syntax: literals . [a-z] [^..] \d \w \s \D \W \S \b ^ $ ( ) (?: ) | * + ? {n} {n,} {n,m} and lazy forms (*? +? ??).
# Offsets in results count codepoints, not bytes.
import str

func cps(s):
    return [c for c in s.codepoints()]

func sub(c, lo, hi):
    return str.from_codepoint(c[lo]) if hi - lo == 1 else [str.from_codepoint(c[i]) for i in range(lo, hi)].join("")

func is_digit(c):
    return c >= 48 and c <= 57

func is_word(c):
    return is_digit(c) or (c >= 65 and c <= 90) or (c >= 97 and c <= 122) or c == 95

func is_space(c):
    return c == 32 or (c >= 9 and c <= 13)

class P:
    let c = nil
    let i = 0
    let ng = 0
    func init(self, pat):
        self.c = cps(pat)

func peek(p):
    return p.c[p.i] if p.i < len(p.c) else -1

func parse_alt(p):
    let alts = [parse_seq(p)]
    while peek(p) == 124:
        p.i += 1
        alts.append(parse_seq(p))
    return alts[0] if len(alts) == 1 else {t: "alt", alts: alts}

func parse_seq(p):
    let items = []
    while p.i < len(p.c) and peek(p) != 124 and peek(p) != 41:
        items.append(parse_quant(p))
    return {t: "seq", items: items}

func read_int(p):
    let n = -1
    while is_digit(peek(p)):
        n = (0 if n < 0 else n) * 10 + (peek(p) - 48)
        p.i += 1
    return n

func parse_quant(p):
    let a = parse_atom(p)
    for _ in range(1):
        let ch = peek(p)
        let mn = 0
        let mx = -1
        if ch == 42:
            p.i += 1
        elif ch == 43:
            mn = 1
            p.i += 1
        elif ch == 63:
            mx = 1
            p.i += 1
        elif ch == 123:
            let save = p.i
            p.i += 1
            let lo = read_int(p)
            if lo < 0:
                p.i = save
                return a
            mn = lo
            mx = lo
            if peek(p) == 44:
                p.i += 1
                let hi = read_int(p)
                mx = hi
            if peek(p) != 125:
                throw error("ValueError", "bad {} quantifier")
            p.i += 1
        else:
            return a
        let lazy = false
        if peek(p) == 63:
            lazy = true
            p.i += 1
        a = {t: "rep", n: a, min: mn, max: mx, lazy: lazy}
    return a

func class_escape(ch):
    # returns ranges for \d \w \s (and negation flag) or nil
    if ch == 100:
        return [false, [[48, 57]]]
    if ch == 68:
        return [true, [[48, 57]]]
    if ch == 119:
        return [false, [[48, 57], [65, 90], [97, 122], [95, 95]]]
    if ch == 87:
        return [true, [[48, 57], [65, 90], [97, 122], [95, 95]]]
    if ch == 115:
        return [false, [[9, 13], [32, 32]]]
    if ch == 83:
        return [true, [[9, 13], [32, 32]]]
    return nil

func esc_char(ch):
    if ch == 110:
        return 10
    if ch == 116:
        return 9
    if ch == 114:
        return 13
    return ch

func parse_atom(p):
    let ch = peek(p)
    p.i += 1
    if ch == 46:
        return {t: "any"}
    if ch == 94:
        return {t: "bol"}
    if ch == 36:
        return {t: "eol"}
    if ch == 40:
        let cap = true
        if peek(p) == 63:
            p.i += 1
            if peek(p) != 58:
                throw error("ValueError", "unsupported group syntax")
            p.i += 1
            cap = false
        let idx = 0
        if cap:
            p.ng += 1
            idx = p.ng
        let inner = parse_alt(p)
        if peek(p) != 41:
            throw error("ValueError", "missing )")
        p.i += 1
        return {t: "grp", n: inner, idx: idx, cap: cap}
    if ch == 91:
        let neg = false
        if peek(p) == 94:
            neg = true
            p.i += 1
        let items = []
        let first = true
        while p.i < len(p.c) and (peek(p) != 93 or first):
            first = false
            let lo = peek(p)
            p.i += 1
            if lo == 92:
                let e = peek(p)
                p.i += 1
                let ce = class_escape(e)
                if ce != nil and not ce[0]:
                    for r in ce[1]:
                        items.append(r)
                    continue
                lo = esc_char(e)
            if peek(p) == 45 and p.i + 1 < len(p.c) and p.c[p.i + 1] != 93:
                p.i += 1
                let hi = peek(p)
                p.i += 1
                items.append([lo, hi])
            else:
                items.append([lo, lo])
        if peek(p) != 93:
            throw error("ValueError", "missing ]")
        p.i += 1
        return {t: "set", neg: neg, items: items}
    if ch == 92:
        let e = peek(p)
        p.i += 1
        if e == 98:
            return {t: "wordb"}
        let ce = class_escape(e)
        if ce != nil:
            return {t: "set", neg: ce[0], items: ce[1]}
        return {t: "char", c: esc_char(e)}
    return {t: "char", c: ch}

export class Regex:
    let ast = nil
    let ngroups = 0
    func init(self, pat):
        let p = P(pat)
        self.ast = parse_alt(p)
        if p.i < len(p.c):
            throw error("ValueError", "unmatched )")
        self.ngroups = p.ng

# match node against text c at position i; k(i) continues and returns the final end or -1
func m(node, c, i, caps, k):
    let t = node.t
    if t == "char":
        return k(i + 1) if i < len(c) and c[i] == node.c else -1
    if t == "any":
        return k(i + 1) if i < len(c) and c[i] != 10 else -1
    if t == "set":
        if i >= len(c):
            return -1
        let hit = false
        for r in node.items:
            if c[i] >= r[0] and c[i] <= r[1]:
                hit = true
                break
        return k(i + 1) if hit != node.neg else -1
    if t == "bol":
        return k(i) if i == 0 else -1
    if t == "eol":
        return k(i) if i == len(c) else -1
    if t == "wordb":
        let a = i > 0 and is_word(c[i - 1])
        let b = i < len(c) and is_word(c[i])
        return k(i) if a != b else -1
    if t == "seq":
        return m_seq(node.items, 0, c, i, caps, k)
    if t == "alt":
        for a in node.alts:
            let r = m(a, c, i, caps, k)
            if r >= 0:
                return r
        return -1
    if t == "grp":
        if not node.cap:
            return m(node.n, c, i, caps, k)
        let old = caps[node.idx]
        let r = m(node.n, c, i, caps, (j) => cap_then(caps, node.idx, i, j, k))
        if r < 0:
            caps[node.idx] = old
        return r
    return m_rep(node, c, i, caps, k, 0)

func cap_then(caps, idx, s, e, k):
    let old = caps[idx]
    caps[idx] = [s, e]
    let r = k(e)
    if r < 0:
        caps[idx] = old
    return r

func m_seq(items, n, c, i, caps, k):
    if n == len(items):
        return k(i)
    return m(items[n], c, i, caps, (j) => m_seq(items, n + 1, c, j, caps, k))

func m_rep(node, c, i, caps, k, count):
    let more = node.max < 0 or count < node.max
    if node.lazy:
        if count >= node.min:
            let r = k(i)
            if r >= 0:
                return r
        if more:
            return m(node.n, c, i, caps, (j) => (-1 if j == i and count >= node.min else m_rep(node, c, j, caps, k, count + 1)))
        return -1
    if more:
        let r = m(node.n, c, i, caps, (j) => (-1 if j == i and count >= node.min else m_rep(node, c, j, caps, k, count + 1)))
        if r >= 0:
            return r
    return k(i) if count >= node.min else -1

# result: {start, end, text, groups}: offsets in codepoints; groups[0] is group 1 (nil when it did not take part)
func run_at(re, c, s):
    let caps = [nil for i in range(re.ngroups + 1)]
    let e = m(re.ast, c, s, caps, (j) => j)
    if e < 0:
        return nil
    let g = []
    for i in range(1, re.ngroups + 1):
        g.append(nil if caps[i] == nil else sub(c, caps[i][0], caps[i][1]))
    return {start: s, end: e, text: sub(c, s, e), groups: g}

export func compile(pat):
    return Regex(pat)

func as_re(r):
    return r if is_instance(r, Regex) else Regex(r)

# first match at or after codepoint offset `start`, or nil
export func search(r, s, start = 0):
    let re = as_re(r)
    let c = cps(s)
    for st in range(start, len(c) + 1):
        let res = run_at(re, c, st)
        if res != nil:
            return res
    return nil

# a match anchored at offset 0 (not necessarily spanning the whole string), or nil
export func match_start(r, s):
    return run_at(as_re(r), cps(s), 0)

export func full_match(r, s):
    let re = as_re(r)
    let c = cps(s)
    let caps = [nil for i in range(re.ngroups + 1)]
    let e = m(re.ast, c, 0, caps, (j) => (j if j == len(c) else -1))
    return e >= 0

export func find_all(r, s):
    let re = as_re(r)
    let c = cps(s)
    let out = []
    let st = 0
    while st <= len(c):
        let res = run_at(re, c, st)
        if res == nil:
            st += 1
        else:
            out.append(res)
            st = res.end + 1 if res.end == res.start else res.end
    return out

# replaces every match; `repl` is a string with \1..\9 group references, or a function taking the match
export func replace(r, s, repl):
    let c = cps(s)
    let out = []
    let last = 0
    for res in find_all(r, s):
        out.append(sub(c, last, res.start) if res.start > last else "")
        if is_instance_str(repl):
            out.append(expand(repl, res))
        else:
            out.append(repl(res))
        last = res.end
    out.append(sub(c, last, len(c)) if len(c) > last else "")
    return out.join("")

func is_instance_str(x):
    return type(x) == "string"

func expand(tpl, res):
    let c = cps(tpl)
    let out = []
    let i = 0
    while i < len(c):
        if c[i] == 92 and i + 1 < len(c) and is_digit(c[i + 1]):
            let g = c[i + 1] - 48
            if g >= 1 and g <= len(res.groups) and res.groups[g - 1] != nil:
                out.append(res.groups[g - 1])
            elif g == 0:
                out.append(res.text)
            i += 2
        else:
            out.append(str.from_codepoint(c[i]))
            i += 1
    return out.join("")

export func split(r, s):
    let c = cps(s)
    let out = []
    let last = 0
    for res in find_all(r, s):
        if res.end == res.start:
            continue
        out.append(sub(c, last, res.start) if res.start > last else "")
        last = res.end
    out.append(sub(c, last, len(c)) if len(c) > last else "")
    return out
