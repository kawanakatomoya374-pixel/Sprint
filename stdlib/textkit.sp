# textkit: a small template engine and a line diff.
import table

# renders `{{ name }}` / `{{ a.b.c }}` from a table of values; `{{{{` / `}}}}` are not special.
# Missing names raise a KeyError. A value is converted with to_string.
export func render(tpl, vars):
    let out = []
    let i = 0
    while true:
        let a = tpl.find("{{", i)
        if a < 0:
            out.append(tpl.slice(i))
            break
        out.append(tpl.slice(i, a))
        let b = tpl.find("}}", a + 2)
        if b < 0:
            throw error("ValueError", "unterminated {{ in template")
        let path = tpl.slice(a + 2, b).trim()
        let cur = vars
        for part in path.split("."):
            if type(cur) != "table" or not has(cur, part):
                throw error("KeyError", "template name '" .. path .. "' not found")
            cur = cur[part]
        out.append(to_string(cur))
        i = b + 2
    return out.join("")

# line diff by longest common subsequence: an array of [op, line] with op "=", "-" or "+"
export func diff_lines(a, b):
    let n = len(a)
    let m = len(b)
    let t = [[0 for j in range(m + 1)] for i in range(n + 1)]
    for i in range(n - 1, -1, -1):
        for j in range(m - 1, -1, -1):
            if a[i] == b[j]:
                t[i][j] = t[i + 1][j + 1] + 1
            else:
                t[i][j] = t[i + 1][j] if t[i + 1][j] >= t[i][j + 1] else t[i][j + 1]
    let out = []
    let i = 0
    let j = 0
    while i < n and j < m:
        if a[i] == b[j]:
            out.append(["=", a[i]])
            i += 1
            j += 1
        elif t[i + 1][j] >= t[i][j + 1]:
            out.append(["-", a[i]])
            i += 1
        else:
            out.append(["+", b[j]])
            j += 1
    while i < n:
        out.append(["-", a[i]])
        i += 1
    while j < m:
        out.append(["+", b[j]])
        j += 1
    return out

# unified-style text of a diff ("  ", "- ", "+ " prefixes)
export func diff_text(a, b):
    let lines = []
    for d in diff_lines(a.split_lines(), b.split_lines()):
        lines.append((" " if d[0] == "=" else d[0]) .. " " .. d[1])
    return lines.join("\n")

# word-wraps text to `width` columns (a longer word stays on its own line)
export func wrap(text, width):
    let lines = []
    let cur = ""
    for w in text.split(" "):
        if w == "":
            continue
        if cur == "":
            cur = w
        elif cur.char_count() + 1 + w.char_count() <= width:
            cur = cur .. " " .. w
        else:
            lines.append(cur)
            cur = w
    if cur != "":
        lines.append(cur)
    return lines
