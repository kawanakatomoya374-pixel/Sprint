import regex

let m = regex.search("(\\d+)-(\\d+)", "tel 03-1234 ok")
print(m.text, m.groups, m.start, m.end)
print(regex.full_match("[a-z]+@[a-z]+\\.com", "bob@site.com"), regex.full_match("a+b", "aaac"))
print([x.text for x in regex.find_all("\\w+", "hello big world")])
print(regex.replace("(\\w+)@(\\w+)", "a@b c@d", "\\2 at \\1"))
print(regex.split(",\\s*", "x, y,z,  w"))
print(regex.match_start("a|bc", "bcd").text, regex.match_start("a*?b", "aaab").text, regex.search("x{2,3}", "axxxxb").text)
print(regex.search("\\bcat\\b", "concat cat").start, regex.search("日本.", "これは日本語").text)
print(regex.replace("\\d", "a1b22", (r) => "<" .. r.text .. ">"))
print(regex.search("(a|b)*c", "ababc").groups, regex.search("z", "abc"))
try:
    regex.compile("(ab")
catch e:
    print(e.kind)
