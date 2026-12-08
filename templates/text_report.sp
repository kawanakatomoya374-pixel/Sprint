# Text report template: regex extraction, template rendering and wrapping.
import regex
import textkit

let log = "2024-03-01 ERROR disk full\n2024-03-02 INFO ok\n2024-03-02 ERROR net down"
let errors = []
for line in log.split_lines():
    let m = regex.search("(\\d+-\\d+-\\d+) ERROR (.*)", line)
    if m != nil:
        errors.append({date: m.groups[0], msg: m.groups[1]})
for e in errors:
    print(textkit.render("{{date}}: {{msg}}", e))
let summary = textkit.render("{{n}} errors found across the log; see lines above for details.", {n: len(errors)})
for l in textkit.wrap(summary, 30):
    print(l)
