# shellx: a richer command line for the desktop Terminal (it replaces proc.Shell.run, and falls back to it for what it does not know)
#   - quoting ('...', "..."), backslash, $VAR / ${VAR} / $?, wildcards (* ?), ~ for the home folder
#   - ; && || | pipes, > >> redirection, < input
#   - about 60 commands: ls cat head tail wc grep sort uniq cut tr sed find tee touch cp mv rm mkdir rmdir stat du tree basename dirname seq expr calc
#     echo printf env export unset set alias which type test [ true false sleep date xxd od hexdump sha256sum md5sum base64 rev nl fold tac
#     diff cmp yes clear history source sh help ...
#
#   import shellx
#   let sh = shellx.ShellX(proc_shell)
#   sh.run("ls /etc | grep -i m | sort -r > /tmp/out.txt; cat /tmp/out.txt")
import regex
import sslcore
import str
import strutil

func fail(msg):
    throw error("ESH", msg)

func chars(s):
    let o = []
    for i in range(len(s)):
        o.append(s.slice(i, i + 1))
    return o

func at(s, i):
    return s.slice(i, i + 1)

func chomp(t):
    return t.slice(0, len(t) - 1) if t.ends_with("\n") else t

func hex_plain(v):
    if v == 0:
        return "0"
    let h = hexn(v, 16)
    let i = 0
    while i < len(h) - 1 and at(h, i) == "0":
        i += 1
    return h.slice(i, len(h))

func lines_of(text):
    if text == "":
        return []
    let p = text.split("\n")
    if len(p) > 0 and p[len(p) - 1] == "":
        p.pop()
    return p

func glob_match(pat, s, pi = 0, si = 0):
    while pi < len(pat):
        let c = at(pat, pi)
        if c == "*":
            while pi < len(pat) and at(pat, pi) == "*":
                pi += 1
            if pi == len(pat):
                return true
            for k in range(si, len(s) + 1):
                if glob_match(pat, s, pi, k):
                    return true
            return false
        if si >= len(s):
            return false
        if c != "?" and c != at(s, si):
            return false
        pi += 1
        si += 1
    return si == len(s)

func has_glob(w):
    return w.contains("*") or w.contains("?")

func is_digit(c):
    return c >= "0" and c <= "9"

func to_num(s):
    let t = s.trim()
    if t == "":
        fail("not a number: " .. s)
    let neg = false
    let i = 0
    if at(t, 0) == "-":
        neg = true
        i = 1
    let v = 0
    let frac = 0.0
    let scale = 1.0
    let seen_dot = false
    while i < len(t):
        let c = at(t, i)
        if c == "." and not seen_dot:
            seen_dot = true
        elif is_digit(c):
            if seen_dot:
                scale = scale / 10.0
                frac += (to_int(c)) * scale
            else:
                v = v * 10 + to_int(c)
        else:
            fail("not a number: " .. s)
        i += 1
    let r = v + frac if seen_dot else v
    return -r if neg else r

# ---- arithmetic: + - * / % ( ) on numbers ----
class Calc:
    let s = ""
    let i = 0
    func init(self, s):
        self.s = s
        self.i = 0
    func ws(self):
        while self.i < len(self.s) and at(self.s, self.i) == " ":
            self.i += 1
    func expr(self):
        let v = self.term()
        while true:
            self.ws()
            if self.i < len(self.s) and (at(self.s, self.i) == "+" or at(self.s, self.i) == "-"):
                let op = at(self.s, self.i)
                self.i += 1
                let r = self.term()
                v = v + r if op == "+" else v - r
            else:
                return v
    func term(self):
        let v = self.factor()
        while true:
            self.ws()
            if self.i < len(self.s) and (at(self.s, self.i) == "*" or at(self.s, self.i) == "/" or at(self.s, self.i) == "%"):
                let op = at(self.s, self.i)
                self.i += 1
                let r = self.factor()
                if op == "*":
                    v = v * r
                else:
                    if r == 0:
                        fail("division by zero")
                    if op == "/":
                        v = v // r if type(v) == "int" and type(r) == "int" else v / r
                    else:
                        v = v % r
            else:
                return v
    func factor(self):
        self.ws()
        if self.i >= len(self.s):
            fail("syntax error")
        let c = at(self.s, self.i)
        if c == "-":
            self.i += 1
            return -self.factor()
        if c == "(":
            self.i += 1
            let v = self.expr()
            self.ws()
            if self.i >= len(self.s) or at(self.s, self.i) != ")":
                fail("missing )")
            self.i += 1
            return v
        let j = self.i
        while j < len(self.s) and (is_digit(at(self.s, j)) or at(self.s, j) == "."):
            j += 1
        if j == self.i:
            fail("syntax error near " .. self.s.slice(self.i, len(self.s)))
        let t = self.s.slice(self.i, j)
        self.i = j
        return to_num(t)

func calc(s):
    let c = Calc(s)
    let v = c.expr()
    c.ws()
    if c.i < len(s):
        fail("syntax error near " .. s.slice(c.i, len(s)))
    return v

func hexn(v, w):
    let d = "0123456789abcdef"
    let out = ""
    for k in range(w):
        out = d.slice(v & 15, (v & 15) + 1) .. out
        v = v >> 4
    return out

const B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"

func b64enc(bytes):
    let out = ""
    let n = len(bytes)
    let i = 0
    while i < n:
        let b0 = bytes[i]
        let b1 = bytes[i + 1] if i + 1 < n else 0
        let b2 = bytes[i + 2] if i + 2 < n else 0
        let v = (b0 << 16) | (b1 << 8) | b2
        out = out .. at(B64, (v >> 18) & 63) .. at(B64, (v >> 12) & 63)
        out = out .. (at(B64, (v >> 6) & 63) if i + 1 < n else "=") .. (at(B64, v & 63) if i + 2 < n else "=")
        i += 3
    return out

func b64dec(text):
    let out = []
    let acc = 0
    let bits = 0
    for c in chars(text):
        if c == "=" or c == "\n" or c == " ":
            continue
        let k = B64.find(c)
        if k < 0:
            fail("invalid base64 input")
        acc = (acc << 6) | k
        bits += 6
        if bits >= 8:
            bits -= 8
            out.append((acc >> bits) & 255)
    return out

export class ShellX:
    let base = nil
    let fs = nil
    let vars = {}
    let aliases = {}
    let code = 0
    let hist = []
    let cmds = {}
    let hooks = {}
    func init(self, base):
        self.base = base
        self.fs = base.fs
        self.vars = {HOME: "/home/user", USER: "user", PWD: "/", SHELL: "/bin/shx", PATH: "/bin", HOSTNAME: "sprintos", TERM: "sprint"}
        self.aliases = {ll: "ls -l", la: "ls -a"}
        self.code = 0
        self.hist = []
        self.hooks = {}
        self.cmds = {}
        self.install_all()
    # extra commands from the host program: main(args, input) -> text
    func add(self, name, f):
        self.cmds[name] = f
    func prompt(self):
        return self.base.prompt()
    # ---- parsing ----
    # a line -> tokens: {k: "w", v, q} words, {k: "op", v} operators
    func tokenize(self, line):
        let toks = []
        let i = 0
        let n = len(line)
        while i < n:
            let c = at(line, i)
            if c == " " or c == "\t":
                i += 1
                continue
            if c == "#":
                break
            if c == ";":
                toks.append({k: "op", v: ";"})
                i += 1
            elif c == "|":
                if i + 1 < n and at(line, i + 1) == "|":
                    toks.append({k: "op", v: "||"})
                    i += 2
                else:
                    toks.append({k: "op", v: "|"})
                    i += 1
            elif c == "&" and i + 1 < n and at(line, i + 1) == "&":
                toks.append({k: "op", v: "&&"})
                i += 2
            elif c == ">":
                if i + 1 < n and at(line, i + 1) == ">":
                    toks.append({k: "op", v: ">>"})
                    i += 2
                else:
                    toks.append({k: "op", v: ">"})
                    i += 1
            elif c == "<":
                toks.append({k: "op", v: "<"})
                i += 1
            else:
                let w = ""
                let quoted = false
                while i < n:
                    let d = at(line, i)
                    if d == " " or d == "\t" or d == ";" or d == "|" or d == ">" or d == "<" or (d == "&" and i + 1 < n and at(line, i + 1) == "&"):
                        break
                    if d == "'":
                        quoted = true
                        i += 1
                        while i < n and at(line, i) != "'":
                            w = w .. at(line, i)
                            i += 1
                        i += 1
                    elif d == "\"":
                        quoted = true
                        i += 1
                        while i < n and at(line, i) != "\"":
                            if at(line, i) == "\\" and i + 1 < n and (at(line, i + 1) == "\"" or at(line, i + 1) == "\\" or at(line, i + 1) == "$"):
                                w = w .. at(line, i + 1)
                                i += 2
                            elif at(line, i) == "$":
                                let r = self.expand_var(line, i)
                                w = w .. r[0]
                                i = r[1]
                            else:
                                w = w .. at(line, i)
                                i += 1
                        i += 1
                    elif d == "\\" and i + 1 < n:
                        quoted = true
                        w = w .. at(line, i + 1)
                        i += 2
                    elif d == "$":
                        let r = self.expand_var(line, i)
                        w = w .. r[0]
                        i = r[1]
                    elif d == "~" and w == "" and (i + 1 >= n or at(line, i + 1) == "/" or at(line, i + 1) == " "):
                        w = self.vars["HOME"]
                        i += 1
                    else:
                        w = w .. d
                        i += 1
                toks.append({k: "w", v: w, q: quoted})
        return toks
    # $NAME is left as a marker while the line is split, and filled in when its command runs (so that `X=5; echo $X` works)
    func expand_var(self, line, i):
        let n = len(line)
        let j = i + 1
        if j < n and at(line, j) == "?":
            return ["\x01?\x02", j + 1]
        if j < n and at(line, j) == "{":
            let e = j + 1
            while e < n and at(line, e) != "}":
                e += 1
            return ["\x01" .. line.slice(j + 1, e) .. "\x02", e + 1]
        let e = j
        while e < n and (at(line, e) == "_" or is_digit(at(line, e)) or (at(line, e) >= "a" and at(line, e) <= "z") or (at(line, e) >= "A" and at(line, e) <= "Z")):
            e += 1
        if e == j:
            return ["$", j]
        return ["\x01" .. line.slice(j, e) .. "\x02", e]
    func subst(self, w):
        if not w.contains("\x01"):
            return w
        let out = ""
        let i = 0
        while i < len(w):
            if at(w, i) == "\x01":
                let e = i + 1
                while e < len(w) and at(w, e) != "\x02":
                    e += 1
                let name = w.slice(i + 1, e)
                out = out .. (to_string(self.code) if name == "?" else (self.vars[name] ?? ""))
                i = e + 1
            else:
                out = out .. at(w, i)
                i += 1
        return out
    func expand_glob(self, w):
        if not has_glob(w):
            return [w]
        let dir = "."
        let pat = w
        let slash = -1
        for k in range(len(w)):
            if at(w, k) == "/":
                slash = k
        if slash >= 0:
            dir = w.slice(0, slash) if slash > 0 else "/"
            pat = w.slice(slash + 1, len(w))
        let out = []
        try:
            for name in self.fs.ls(dir):
                if (at(name, 0) != "." or at(pat, 0) == ".") and glob_match(pat, name):
                    out.append(name if slash < 0 else (dir .. "/" .. name if dir != "/" else "/" .. name))
        catch e:
            pass
        return out if len(out) > 0 else [w]
    # ---- running ----
    func run(self, line):
        let t = line.trim()
        if t == "":
            return ""
        self.hist.append(t)
        try:
            let toks = self.tokenize(t)
            return self.run_list(toks)
        catch e:
            self.code = 1
            return "sh: " .. to_string(e)
    # tokens split by ; && || into pipelines
    func run_list(self, toks):
        let out = []
        let i = 0
        let cur = []
        let pending = ";"
        let items = []
        for tk in toks:
            if tk.k == "op" and (tk.v == ";" or tk.v == "&&" or tk.v == "||"):
                items.append([pending, cur])
                pending = tk.v
                cur = []
            else:
                cur.append(tk)
        items.append([pending, cur])
        for it in items:
            if len(it[1]) == 0:
                continue
            if it[0] == "&&" and self.code != 0:
                continue
            if it[0] == "||" and self.code == 0:
                continue
            let r = self.run_pipeline(it[1])
            if r != "":
                out.append(r)
        return out.join("\n")
    func run_pipeline(self, toks):
        let cmds = []
        let cur = []
        for tk in toks:
            if tk.k == "op" and tk.v == "|":
                cmds.append(cur)
                cur = []
            else:
                cur.append(tk)
        cmds.append(cur)
        let data = ""
        let final = ""
        for ci in range(len(cmds)):
            let r = self.run_command(cmds[ci], data)
            data = r
        return data
    func run_command(self, toks, input):
        let words = []
        let redir_out = nil
        let append = false
        let redir_in = nil
        let i = 0
        while i < len(toks):
            let tk = toks[i]
            if tk.k == "op":
                if i + 1 >= len(toks) or toks[i + 1].k != "w":
                    fail("syntax error near " .. tk.v)
                if tk.v == ">" or tk.v == ">>":
                    redir_out = self.subst(toks[i + 1].v)
                    append = tk.v == ">>"
                elif tk.v == "<":
                    redir_in = self.subst(toks[i + 1].v)
                i += 2
                continue
            if tk.q:
                words.append(self.subst(tk.v))
            else:
                for g in self.expand_glob(self.subst(tk.v)):
                    words.append(g)
            i += 1
        if len(words) == 0:
            return ""
        # NAME=value
        if len(words) == 1 and not toks[0].q and words[0].contains("=") and words[0][0] != "=":
            let k = words[0].find("=")
            self.vars[words[0].slice(0, k)] = words[0].slice(k + 1, len(words[0]))
            self.code = 0
            return ""
        let cmd = words[0]
        if cmd in self.aliases and not (self.aliases[cmd] == cmd):
            let pre = self.aliases[cmd].split(" ").filter(w => w != "")
            words = pre + words.slice(1, len(words))
            cmd = words[0]
        let args = words.slice(1, len(words))
        if redir_in != nil:
            input = self.fs.read(redir_in)
        self.code = 0
        let out = ""
        try:
            out = self.exec(cmd, args, input, words)
        catch e:
            self.code = 1
            out = cmd .. ": " .. self.msg(e)
        if redir_out != nil:
            if append and self.fs.exists(redir_out):
                self.fs.write(redir_out, self.fs.read(redir_out) .. out .. ("\n" if out != "" else ""))
            else:
                self.fs.write(redir_out, out .. ("\n" if out != "" else ""))
            return ""
        return out
    func msg(self, e):
        let s = to_string(e)
        return s
    func exec(self, cmd, args, input, words):
        if cmd in self.cmds:
            return self.cmds[cmd](args, input)
        if cmd in self.builtins():
            return self.builtins()[cmd](args, input)
        # the base shell: its builtins (ps, kill, ...) and the programs installed in it
        let r = self.base.run(words.join(" "))
        if r.ends_with(": command not found"):
            self.code = 127
        return r
    func path(self, p):
        return p
    func text_of(self, args, input):
        # the files named in args (or the input when none) as one text
        let files = args.filter(a => not (a.starts_with("-") and len(a) > 1))
        if len(files) == 0:
            return input
        let parts = []
        for f in files:
            parts.append(self.fs.read(f))
        return parts.join("")
    func flags(self, args):
        let f = {}
        for a in args:
            if a.starts_with("-") and len(a) > 1 and not is_digit(at(a, 1)):
                for c in chars(a.slice(1, len(a))):
                    f[c] = true
        return f
    func positional(self, args):
        return args.filter(a => not (a.starts_with("-") and len(a) > 1 and not is_digit(at(a, 1))))
    func num_opt(self, args, flag, dflt):
        # -n 5 / -n5 / -5
        for i in range(len(args)):
            let a = args[i]
            if a == "-" .. flag and i + 1 < len(args):
                return to_int(args[i + 1])
            if a.starts_with("-" .. flag) and len(a) > 2:
                return to_int(a.slice(2, len(a)))
        return dflt
    func strip_num_opt(self, args, flag):
        let out = []
        let skip = false
        for i in range(len(args)):
            if skip:
                skip = false
                continue
            if args[i] == "-" .. flag and i + 1 < len(args):
                skip = true
                continue
            if args[i].starts_with("-" .. flag) and len(args[i]) > 2:
                continue
            out.append(args[i])
        return out
    func builtins(self):
        return self.table
    let table = {}
    func install_all(self):
        let sh = self
        let t = {}
        t["echo"] = (a, inp) => sh.c_echo(a)
        t["printf"] = (a, inp) => sh.c_printf(a)
        t["cat"] = (a, inp) => sh.c_cat(a, inp)
        t["tac"] = (a, inp) => sh.rev_list(lines_of(sh.text_of(a, inp))).join("\n")
        t["rev"] = (a, inp) => lines_of(sh.text_of(a, inp)).map(l => sh.revstr(l)).join("\n")
        t["nl"] = (a, inp) => sh.c_nl(a, inp)
        t["ls"] = (a, inp) => sh.c_ls(a)
        t["cd"] = (a, inp) => sh.c_cd(a)
        t["pwd"] = (a, inp) => sh.fs.cwd
        t["mkdir"] = (a, inp) => sh.c_mkdir(a)
        t["rmdir"] = (a, inp) => sh.c_rmdir(a)
        t["rm"] = (a, inp) => sh.c_rm(a)
        t["cp"] = (a, inp) => sh.c_cp(a)
        t["mv"] = (a, inp) => sh.c_mv(a)
        t["touch"] = (a, inp) => sh.c_touch(a)
        t["head"] = (a, inp) => sh.c_head(a, inp)
        t["tail"] = (a, inp) => sh.c_tail(a, inp)
        t["wc"] = (a, inp) => sh.c_wc(a, inp)
        t["grep"] = (a, inp) => sh.c_grep(a, inp)
        t["egrep"] = (a, inp) => sh.c_grep(["-E"] + a, inp)
        t["sort"] = (a, inp) => sh.c_sort(a, inp)
        t["uniq"] = (a, inp) => sh.c_uniq(a, inp)
        t["cut"] = (a, inp) => sh.c_cut(a, inp)
        t["tr"] = (a, inp) => sh.c_tr(a, inp)
        t["sed"] = (a, inp) => sh.c_sed(a, inp)
        t["find"] = (a, inp) => sh.c_find(a)
        t["tee"] = (a, inp) => sh.c_tee(a, inp)
        t["stat"] = (a, inp) => sh.c_stat(a)
        t["du"] = (a, inp) => sh.c_du(a)
        t["tree"] = (a, inp) => sh.fs.walk(a[0] if len(a) > 0 else ".").join("\n")
        t["basename"] = (a, inp) => sh.c_basename(a)
        t["dirname"] = (a, inp) => sh.c_dirname(a)
        t["seq"] = (a, inp) => sh.c_seq(a)
        t["expr"] = (a, inp) => sh.c_expr(a)
        t["calc"] = (a, inp) => sh.c_expr(a)
        t["bc"] = (a, inp) => sh.c_bc(a, inp)
        t["env"] = (a, inp) => sh.c_env()
        t["printenv"] = (a, inp) => sh.c_env()
        t["set"] = (a, inp) => sh.c_env()
        t["export"] = (a, inp) => sh.c_export(a)
        t["unset"] = (a, inp) => sh.c_unset(a)
        t["alias"] = (a, inp) => sh.c_alias(a)
        t["unalias"] = (a, inp) => sh.c_unalias(a)
        t["which"] = (a, inp) => sh.c_which(a)
        t["type"] = (a, inp) => sh.c_which(a)
        t["true"] = (a, inp) => ""
        t["false"] = (a, inp) => sh.c_false()
        t["test"] = (a, inp) => sh.c_test(a)
        t["["] = (a, inp) => sh.c_test(a.slice(0, len(a) - 1) if len(a) > 0 and a[len(a) - 1] == "]" else a)
        t["whoami"] = (a, inp) => sh.vars["USER"]
        t["id"] = (a, inp) => "uid=1000(" .. sh.vars["USER"] .. ") gid=1000(" .. sh.vars["USER"] .. ")"
        t["hostname"] = (a, inp) => sh.vars["HOSTNAME"]
        t["yes"] = (a, inp) => sh.c_yes(a)
        t["xxd"] = (a, inp) => sh.c_xxd(a, inp)
        t["hexdump"] = (a, inp) => sh.c_xxd(a, inp)
        t["od"] = (a, inp) => sh.c_xxd(a, inp)
        t["sha256sum"] = (a, inp) => sh.c_sum(a, inp, 256)
        t["sha1sum"] = (a, inp) => sh.c_sum(a, inp, 1)
        t["base64"] = (a, inp) => sh.c_base64(a, inp)
        t["diff"] = (a, inp) => sh.c_diff(a)
        t["cmp"] = (a, inp) => sh.c_cmp(a)
        t["fold"] = (a, inp) => sh.c_fold(a, inp)
        t["history"] = (a, inp) => sh.c_history()
        t["source"] = (a, inp) => sh.c_source(a)
        t["."] = (a, inp) => sh.c_source(a)
        t["sh"] = (a, inp) => sh.c_source(a)
        t["file"] = (a, inp) => sh.c_file(a)
        t["ln"] = (a, inp) => sh.c_cp(a.filter(x => x != "-s"))
        t["tolower"] = (a, inp) => inp.lower()
        t["toupper"] = (a, inp) => inp.upper()
        t["more"] = (a, inp) => sh.c_cat(a, inp)
        t["less"] = (a, inp) => sh.c_cat(a, inp)
        t["sleep"] = (a, inp) => ""
        t["exit"] = (a, inp) => ""
        t["clear"] = (a, inp) => ""
        t["help"] = (a, inp) => sh.c_help()
        self.table = t
    # ---- the commands ----
    func rev_list(self, l):
        let o = []
        for i in range(len(l) - 1, -1, -1):
            o.append(l[i])
        return o
    func revstr(self, s):
        let o = ""
        for i in range(len(s) - 1, -1, -1):
            o = o .. at(s, i)
        return o
    func c_false(self):
        self.code = 1
        return ""
    func c_echo(self, a):
        let nl = true
        let args = a
        if len(a) > 0 and a[0] == "-n":
            nl = false
            args = a.slice(1, len(a))
        let s = args.join(" ")
        return s.replace("\\n", "\n").replace("\\t", "\t") if false else s
    func c_printf(self, a):
        if len(a) == 0:
            return ""
        let f = a[0].replace("\\n", "\n").replace("\\t", "\t")
        let out = ""
        let k = 1
        let i = 0
        while i < len(f):
            if at(f, i) == "%" and i + 1 < len(f):
                let d = at(f, i + 1)
                if d == "%":
                    out = out .. "%"
                elif d == "s" or d == "d" or d == "x" or d == "c":
                    let v = a[k] if k < len(a) else ""
                    k += 1
                    if d == "d":
                        out = out .. to_string(to_int(v))
                    elif d == "x":
                        out = out .. hex_plain(to_int(v))
                    else:
                        out = out .. v
                else:
                    out = out .. "%" .. d
                i += 2
            else:
                out = out .. at(f, i)
                i += 1
        return chomp(out)
    func c_cat(self, a, inp):
        let n = self.flags(a)
        let t = self.text_of(a, inp)
        if "n" in n:
            let ls = lines_of(t)
            let o = []
            for i in range(len(ls)):
                o.append(strutil.pad_left(to_string(i + 1), 6) .. "  " .. ls[i])
            return o.join("\n")
        return chomp(t)
    func c_nl(self, a, inp):
        let ls = lines_of(self.text_of(a, inp))
        let o = []
        for i in range(len(ls)):
            o.append(strutil.pad_left(to_string(i + 1), 6) .. "  " .. ls[i])
        return o.join("\n")
    func c_ls(self, a):
        let f = self.flags(a)
        let ps = self.positional(a)
        if len(ps) == 0:
            ps = ["."]
        let out = []
        for p in ps:
            if not self.fs.exists(p):
                fail("cannot access '" .. p .. "': No such file or directory")
            if len(ps) > 1 and self.fs.is_dir(p):
                out.append(p .. ":")
            let names = self.fs.ls(p)
            if not ("a" in f):
                names = names.filter(n => n[0] != ".")
            let rows = []
            for n in names:
                let full = p .. "/" .. n if p != "/" else "/" .. n
                if "l" in f:
                    let st = self.fs.stat(full) if self.fs.is_dir(p) else self.fs.stat(p)
                    rows.append(("d" if st.kind == "dir" else "-") .. "rw-r--r--  " .. strutil.pad_left(to_string(st.size), 7) .. "  " .. n .. ("/" if st.kind == "dir" else ""))
                elif "F" in f and self.fs.is_dir(full):
                    rows.append(n .. "/")
                else:
                    rows.append(n)
            if "l" in f or "1" in f:
                out.append(rows.join("\n"))
            else:
                out.append(rows.join("  "))
        return out.filter(x => x != "").join("\n")
    func c_cd(self, a):
        let p = a[0] if len(a) > 0 else self.vars["HOME"]
        self.fs.chdir(p)
        self.vars["PWD"] = self.fs.cwd
        return ""
    func c_mkdir(self, a):
        for p in self.positional(a):
            self.fs.mkdir(p, true)
        return ""
    func c_rmdir(self, a):
        for p in self.positional(a):
            if len(self.fs.ls(p)) > 0:
                fail("failed to remove '" .. p .. "': Directory not empty")
            self.fs.rm(p, false)
        return ""
    func c_rm(self, a):
        let f = self.flags(a)
        for p in self.positional(a):
            if not self.fs.exists(p):
                if "f" in f:
                    continue
                fail("cannot remove '" .. p .. "': No such file or directory")
            if self.fs.is_dir(p) and not ("r" in f or "R" in f):
                fail("cannot remove '" .. p .. "': Is a directory")
            self.fs.rm(p, "r" in f or "R" in f)
        return ""
    func c_cp(self, a):
        let ps = self.positional(a)
        if len(ps) < 2:
            fail("missing file operand")
        let dst = ps[len(ps) - 1]
        for k in range(len(ps) - 1):
            let d = dst
            if self.fs.exists(dst) and self.fs.is_dir(dst):
                d = dst .. "/" .. self.base_of(ps[k])
            self.fs.cp(ps[k], d)
        return ""
    func c_mv(self, a):
        let ps = self.positional(a)
        if len(ps) < 2:
            fail("missing file operand")
        let dst = ps[len(ps) - 1]
        for k in range(len(ps) - 1):
            let d = dst
            if self.fs.exists(dst) and self.fs.is_dir(dst):
                d = dst .. "/" .. self.base_of(ps[k])
            self.fs.mv(ps[k], d)
        return ""
    func base_of(self, p):
        let q = p
        while len(q) > 1 and q.ends_with("/"):
            q = q.slice(0, len(q) - 1)
        let k = -1
        for i in range(len(q)):
            if at(q, i) == "/":
                k = i
        return q if k < 0 else q.slice(k + 1, len(q))
    func c_touch(self, a):
        for p in self.positional(a):
            if not self.fs.exists(p):
                self.fs.write(p, "")
        return ""
    func c_head(self, a, inp):
        let n = self.num_opt(a, "n", 10)
        let rest = self.strip_num_opt(a, "n")
        let ls = lines_of(self.text_of(rest, inp))
        return ls.slice(0, n if n < len(ls) else len(ls)).join("\n")
    func c_tail(self, a, inp):
        let n = self.num_opt(a, "n", 10)
        let rest = self.strip_num_opt(a, "n")
        let ls = lines_of(self.text_of(rest, inp))
        return ls.slice(len(ls) - n if n < len(ls) else 0, len(ls)).join("\n")
    func c_wc(self, a, inp):
        let f = self.flags(a)
        let files = self.positional(a)
        let rows = []
        let texts = []
        if len(files) == 0:
            texts.append(["", inp])
        else:
            for p in files:
                texts.append([p, self.fs.read(p)])
        let tl = 0
        let tw = 0
        let tc = 0
        for tx in texts:
            let t = tx[1]
            let l = len(lines_of(t))
            let w = len(t.split(" ").filter(x => x != "")) if false else self.count_words(t)
            let c = len(t)
            tl += l
            tw += w
            tc += c
            let cols = []
            if "l" in f or "w" in f or "c" in f:
                if "l" in f:
                    cols.append(to_string(l))
                if "w" in f:
                    cols.append(to_string(w))
                if "c" in f:
                    cols.append(to_string(c))
            else:
                cols = [to_string(l), to_string(w), to_string(c)]
            rows.append(cols.join(" ") .. (" " .. tx[0] if tx[0] != "" else ""))
        return rows.join("\n")
    func count_words(self, t):
        let n = 0
        let inw = false
        for c in chars(t):
            if c == " " or c == "\n" or c == "\t":
                inw = false
            elif not inw:
                inw = true
                n += 1
        return n
    func c_grep(self, a, inp):
        let f = self.flags(a)
        let ps = self.positional(a)
        if len(ps) == 0:
            fail("usage: grep [-ivncE] pattern [file...]")
        let pat = ps[0]
        let files = ps.slice(1, len(ps))
        let re = nil
        if "E" in f or "e" in f or has_regex_chars(pat):
            try:
                re = regex.compile(pat.lower() if "i" in f else pat)
            catch e:
                re = nil
        let out = []
        let cnt = 0
        let srcs = []
        if len(files) == 0:
            srcs.append(["", inp])
        else:
            for p in files:
                srcs.append([p, self.fs.read(p)])
        for sv in srcs:
            let ls = lines_of(sv[1])
            for i in range(len(ls)):
                let l = ls[i]
                let hay = l.lower() if "i" in f else l
                let hit = false
                if re != nil:
                    hit = regex.search(re, hay) != nil
                else:
                    hit = hay.contains(pat.lower() if "i" in f else pat)
                if "v" in f:
                    hit = not hit
                if hit:
                    cnt += 1
                    let pre = ""
                    if len(srcs) > 1:
                        pre = sv[0] .. ":"
                    if "n" in f:
                        pre = pre .. to_string(i + 1) .. ":"
                    out.append(pre .. l)
        if cnt == 0:
            self.code = 1
        if "c" in f:
            return to_string(cnt)
        return out.join("\n")
    func c_sort(self, a, inp):
        let f = self.flags(a)
        let ls = lines_of(self.text_of(a, inp))
        if "n" in f:
            ls.sort((x, y) => self.lead_num(x) < self.lead_num(y))
        else:
            ls.sort()
        if "r" in f:
            ls = self.rev_list(ls)
        if "u" in f:
            let o = []
            for l in ls:
                if len(o) == 0 or o[len(o) - 1] != l:
                    o.append(l)
            ls = o
        return ls.join("\n")
    func lead_num(self, s):
        let t = s.trim()
        let i = 0
        let neg = false
        if i < len(t) and at(t, i) == "-":
            neg = true
            i += 1
        let v = 0
        while i < len(t) and is_digit(at(t, i)):
            v = v * 10 + to_int(at(t, i))
            i += 1
        return -v if neg else v
    func c_uniq(self, a, inp):
        let f = self.flags(a)
        let ls = lines_of(self.text_of(a, inp))
        let out = []
        let last = nil
        let n = 0
        for l in ls:
            if last != nil and l == last:
                n += 1
            else:
                if last != nil:
                    out.append(strutil.pad_left(to_string(n), 7) .. " " .. last if "c" in f else last)
                last = l
                n = 1
        if last != nil:
            out.append(strutil.pad_left(to_string(n), 7) .. " " .. last if "c" in f else last)
        return out.join("\n")
    func c_cut(self, a, inp):
        let delim = "\t"
        let fields = nil
        let chars = nil
        let files = []
        let i = 0
        while i < len(a):
            let x = a[i]
            if x == "-d" and i + 1 < len(a):
                delim = a[i + 1]
                i += 2
            elif x.starts_with("-d") and len(x) > 2:
                delim = x.slice(2, len(x))
                i += 1
            elif x == "-f" and i + 1 < len(a):
                fields = a[i + 1]
                i += 2
            elif x.starts_with("-f") and len(x) > 2:
                fields = x.slice(2, len(x))
                i += 1
            elif x == "-c" and i + 1 < len(a):
                chars = a[i + 1]
                i += 2
            elif x.starts_with("-c") and len(x) > 2:
                chars = x.slice(2, len(x))
                i += 1
            else:
                files.append(x)
                i += 1
        let spec = fields if fields != nil else chars
        if spec == nil:
            fail("you must specify a list of bytes, characters, or fields")
        let want = self.ranges(spec)
        let out = []
        for l in lines_of(self.text_of(files, inp)):
            if chars != nil:
                let o = ""
                for k in range(len(l)):
                    if self.in_ranges(want, k + 1, len(l)):
                        o = o .. at(l, k)
                out.append(o)
            else:
                let parts = l.split(delim)
                let o = []
                for k in range(len(parts)):
                    if self.in_ranges(want, k + 1, len(parts)):
                        o.append(parts[k])
                out.append(o.join(delim))
        return out.join("\n")
    func ranges(self, spec):
        let rs = []
        for part in spec.split(","):
            let d = part.find("-")
            if d < 0:
                rs.append([to_int(part), to_int(part)])
            else:
                rs.append([to_int(part.slice(0, d)) if d > 0 else 1, to_int(part.slice(d + 1, len(part))) if d + 1 < len(part) else 1000000])
        return rs
    func in_ranges(self, rs, k, n):
        for r in rs:
            if k >= r[0] and k <= r[1]:
                return true
        return false
    func expand_set(self, s):
        let out = ""
        let i = 0
        while i < len(s):
            if i + 2 < len(s) and at(s, i + 1) == "-":
                let c0 = str.to_bytes(at(s, i))[0]
                let c1 = str.to_bytes(at(s, i + 2))[0]
                for c in range(c0, c1 + 1):
                    out = out .. str.from_codepoint(c)
                i += 3
            elif at(s, i) == "\\" and i + 1 < len(s):
                out = out .. ("\n" if at(s, i + 1) == "n" else ("\t" if at(s, i + 1) == "t" else at(s, i + 1)))
                i += 2
            else:
                out = out .. at(s, i)
                i += 1
        return out
    func c_tr(self, a, inp):
        let f = self.flags(a)
        let ps = self.positional(a)
        if len(ps) == 0:
            fail("missing operand")
        let fset = self.expand_set(ps[0])
        if "d" in f:
            let o = ""
            for c in chars(inp):
                if not fset.contains(c):
                    o = o .. c
            return o
        let tset = self.expand_set(ps[1]) if len(ps) > 1 else fset
        let o = ""
        for c in chars(inp):
            let k = fset.find(c)
            if k >= 0:
                o = o .. (at(tset, k) if k < len(tset) else at(tset, len(tset) - 1))
            else:
                o = o .. c
        return o
    func c_sed(self, a, inp):
        let ps = self.positional(a)
        if len(ps) == 0:
            fail("usage: sed 's/old/new/[g]' [file]")
        let script = ps[0]
        let text = self.text_of(ps.slice(1, len(ps)), inp)
        if script.starts_with("s") and len(script) > 2:
            let d = at(script, 1)
            let parts = script.slice(2, len(script)).split(d)
            if len(parts) < 2:
                fail("unterminated `s' command")
            let re = regex.compile(parts[0])
            let flag = parts[2] if len(parts) > 2 else ""
            let o = []
            for l in lines_of(text):
                if flag.contains("g"):
                    o.append(regex.replace(re, l, parts[1]))
                else:
                    let m = regex.search(re, l)
                    if m == nil:
                        o.append(l)
                    else:
                        let cps = l
                        o.append(l.slice(0, m.start) .. parts[1] .. l.slice(m.end, len(l)))
            return o.join("\n")
        if script.ends_with("d") and script.starts_with("/"):
            let pat = script.slice(1, len(script) - 2)
            return lines_of(text).filter(l => not l.contains(pat)).join("\n")
        if script.ends_with("p") and script.starts_with("/"):
            let pat = script.slice(1, len(script) - 2)
            return lines_of(text).filter(l => l.contains(pat)).join("\n")
        fail("unsupported script (use s/old/new/g or /text/d)")
    func c_find(self, a):
        let root = "."
        let name = nil
        let kind = nil
        let i = 0
        let first = true
        while i < len(a):
            if a[i] == "-name" and i + 1 < len(a):
                name = a[i + 1]
                i += 2
            elif a[i] == "-type" and i + 1 < len(a):
                kind = a[i + 1]
                i += 2
            elif first and not a[i].starts_with("-"):
                root = a[i]
                i += 1
            else:
                i += 1
            first = false
        let out = []
        for p in self.fs.walk(root):
            let full = p
            let isd = false
            try:
                isd = self.fs.is_dir(full)
            catch e:
                isd = false
            if kind == "d" and not isd:
                continue
            if kind == "f" and isd:
                continue
            if name != nil and not glob_match(name, self.base_of(full)):
                continue
            out.append(full)
        return out.join("\n")
    func c_tee(self, a, inp):
        let f = self.flags(a)
        for p in self.positional(a):
            if "a" in f and self.fs.exists(p):
                self.fs.write(p, self.fs.read(p) .. inp .. "\n")
            else:
                self.fs.write(p, inp .. "\n")
        return inp
    func c_stat(self, a):
        let out = []
        for p in self.positional(a):
            let st = self.fs.stat(p)
            out.append("  File: " .. p .. "\n  Size: " .. to_string(st.size) .. "\n  Type: " .. ("directory" if st.kind == "dir" else "regular file"))
        return out.join("\n")
    func du_of(self, p):
        if not self.fs.is_dir(p):
            return len(self.fs.read(p))
        let n = 0
        for c in self.fs.ls(p):
            n += self.du_of(p .. "/" .. c if p != "/" else "/" .. c)
        return n
    func c_du(self, a):
        let ps = self.positional(a)
        if len(ps) == 0:
            ps = ["."]
        return ps.map(p => to_string(self.du_of(p)) .. "\t" .. p).join("\n")
    func c_basename(self, a):
        let b = self.base_of(a[0])
        if len(a) > 1 and b.ends_with(a[1]):
            b = b.slice(0, len(b) - len(a[1]))
        return b
    func c_dirname(self, a):
        let p = a[0]
        let k = -1
        for i in range(len(p)):
            if at(p, i) == "/":
                k = i
        return "." if k < 0 else ("/" if k == 0 else p.slice(0, k))
    func c_seq(self, a):
        let lo = 1
        let step = 1
        let hi = 1
        if len(a) == 1:
            hi = to_int(a[0])
        elif len(a) == 2:
            lo = to_int(a[0])
            hi = to_int(a[1])
        elif len(a) >= 3:
            lo = to_int(a[0])
            step = to_int(a[1])
            hi = to_int(a[2])
        let o = []
        let v = lo
        while (step > 0 and v <= hi) or (step < 0 and v >= hi):
            o.append(to_string(v))
            v += step
            if len(o) > 100000:
                break
        return o.join("\n")
    func c_expr(self, a):
        let v = calc(a.join(" "))
        return to_string(v)
    func c_bc(self, a, inp):
        let src = a.join(" ") if len(a) > 0 else inp
        return lines_of(src.replace(";", "\n")).map(l => to_string(calc(l))).join("\n")
    func c_env(self):
        let ks = []
        for k, v in self.vars:
            ks.append(k)
        ks.sort()
        return ks.map(k => k .. "=" .. self.vars[k]).join("\n")
    func c_export(self, a):
        for x in a:
            let k = x.find("=")
            if k > 0:
                self.vars[x.slice(0, k)] = x.slice(k + 1, len(x))
        return ""
    func c_unset(self, a):
        for x in a:
            self.vars[x] = nil
        return ""
    func c_alias(self, a):
        if len(a) == 0:
            let ks = []
            for k, v in self.aliases:
                ks.append(k)
            ks.sort()
            return ks.map(k => "alias " .. k .. "='" .. self.aliases[k] .. "'").join("\n")
        for x in a:
            let k = x.find("=")
            if k > 0:
                self.aliases[x.slice(0, k)] = x.slice(k + 1, len(x))
        return ""
    func c_unalias(self, a):
        for x in a:
            self.aliases[x] = nil
        return ""
    func c_which(self, a):
        let o = []
        for x in a:
            if x in self.table or x in self.cmds:
                o.append(x .. " is a shell builtin")
            elif x in self.base.programs:
                o.append("/bin/" .. x)
            else:
                self.code = 1
        return o.join("\n")
    func c_test(self, a):
        let r = self.eval_test(a)
        self.code = 0 if r else 1
        return ""
    func eval_test(self, a):
        if len(a) == 0:
            return false
        if a[0] == "!":
            return not self.eval_test(a.slice(1, len(a)))
        if len(a) == 2:
            if a[0] == "-e":
                return self.fs.exists(a[1])
            if a[0] == "-f":
                return self.fs.is_file(a[1])
            if a[0] == "-d":
                return self.fs.is_dir(a[1])
            if a[0] == "-z":
                return a[1] == ""
            if a[0] == "-n":
                return a[1] != ""
        if len(a) == 3:
            let x = a[0]
            let y = a[2]
            let op = a[1]
            if op == "=" or op == "==":
                return x == y
            if op == "!=":
                return x != y
            if op == "-eq":
                return to_num(x) == to_num(y)
            if op == "-ne":
                return to_num(x) != to_num(y)
            if op == "-lt":
                return to_num(x) < to_num(y)
            if op == "-le":
                return to_num(x) <= to_num(y)
            if op == "-gt":
                return to_num(x) > to_num(y)
            if op == "-ge":
                return to_num(x) >= to_num(y)
        return a[0] != ""
    func c_yes(self, a):
        let s = a.join(" ") if len(a) > 0 else "y"
        let o = []
        for i in range(20):
            o.append(s)
        return o.join("\n")
    func c_xxd(self, a, inp):
        let t = self.text_of(a, inp)
        let bytes = sslcore.from_str(t)
        let o = []
        let i = 0
        while i < len(bytes):
            let hx = ""
            let asc = ""
            for k in range(16):
                if i + k < len(bytes):
                    let b = bytes[i + k]
                    hx = hx .. hexn(b, 2)
                    asc = asc .. (str.from_codepoint(b) if b >= 32 and b < 127 else ".")
                else:
                    hx = hx .. "  "
                if k % 2 == 1:
                    hx = hx .. " "
            o.append(hexn(i, 8) .. ": " .. hx .. " " .. asc)
            i += 16
        return o.join("\n")
    func c_sum(self, a, inp, bits):
        let files = self.positional(a)
        let srcs = []
        if len(files) == 0:
            srcs.append(["-", inp])
        else:
            for p in files:
                srcs.append([p, self.fs.read(p)])
        return srcs.map(s => sslcore.hex(sslcore.hash(bits, sslcore.from_str(s[1]))) .. "  " .. s[0]).join("\n")
    func c_base64(self, a, inp):
        let f = self.flags(a)
        let t = self.text_of(a, inp)
        if "d" in f:
            return sslcore.to_str(b64dec(t))
        return b64enc(sslcore.from_str(t))
    func c_diff(self, a):
        let ps = self.positional(a)
        if len(ps) < 2:
            fail("missing operand")
        let x = lines_of(self.fs.read(ps[0]))
        let y = lines_of(self.fs.read(ps[1]))
        let o = []
        let n = len(x) if len(x) > len(y) else len(y)
        for i in range(n):
            let l = x[i] if i < len(x) else nil
            let r = y[i] if i < len(y) else nil
            if l != r:
                if l != nil:
                    o.append("< " .. l)
                if r != nil:
                    o.append("> " .. r)
        self.code = 1 if len(o) > 0 else 0
        return o.join("\n")
    func c_cmp(self, a):
        let ps = self.positional(a)
        if len(ps) < 2:
            fail("missing operand")
        let same = self.fs.read(ps[0]) == self.fs.read(ps[1])
        self.code = 0 if same else 1
        return "" if same else ps[0] .. " " .. ps[1] .. " differ"
    func c_fold(self, a, inp):
        let w = self.num_opt(a, "w", 80)
        let o = []
        for l in lines_of(self.text_of(self.strip_num_opt(a, "w"), inp)):
            let i = 0
            if l == "":
                o.append("")
            while i < len(l):
                o.append(l.slice(i, i + w if i + w < len(l) else len(l)))
                i += w
        return o.join("\n")
    func c_history(self):
        let o = []
        for i in range(len(self.hist)):
            o.append(strutil.pad_left(to_string(i + 1), 5) .. "  " .. self.hist[i])
        return o.join("\n")
    func c_source(self, a):
        if len(a) == 0:
            fail("filename argument required")
        let o = []
        for l in lines_of(self.fs.read(a[0])):
            if l.starts_with("#!"):
                continue
            let r = self.run(l)
            if r != "":
                o.append(r)
        return o.join("\n")
    func c_file(self, a):
        let o = []
        for p in a:
            if self.fs.is_dir(p):
                o.append(p .. ": directory")
            else:
                let t = self.fs.read(p)
                o.append(p .. ": " .. ("ASCII text" if len(t) < 100000 else "data"))
        return o.join("\n")
    func c_help(self):
        let names = []
        for k, v in self.table:
            names.append(k)
        for k, v in self.cmds:
            names.append(k)
        for k, v in self.base.programs:
            names.append(k)
        for k in ["ps", "kill"]:
            names.append(k)
        names.sort()
        let u = []
        for n in names:
            if len(u) == 0 or u[len(u) - 1] != n:
                u.append(n)
        return "Commands:\n" .. u.join(" ") .. "\n\nSyntax: a | b   a > file   a >> file   a < file   a && b   a || b   a ; b   $VAR   'quotes'   * ? wildcards"

func has_regex_chars(p):
    for c in chars(p):
        if c == "^" or c == "$" or c == "[" or c == "(" or c == "|" or c == "+" or c == "\\" or c == "*" or c == "?" or c == "{":
            return true
    return false
