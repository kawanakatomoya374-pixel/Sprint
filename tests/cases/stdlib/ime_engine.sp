import str
import ime

func typed(m, s):
    let out = ""
    for c in s.codepoints():
        let r = m.text(str.from_codepoint(c))
        if r != nil:
            out = out .. r
    return out

let m = ime.Ime()
m.on = true
typed(m, "konnnichiha")
print(m.preedit())
m.reset()
typed(m, "gakkou")
print(m.preedit())
m.reset()
typed(m, "kyouto")
print(m.preedit())
m.reset()
typed(m, "shinbun")
print(m.preedit())
m.reset()
typed(m, "nihongo")
print(m.preedit())
m.key("Space")
print(m.preedit())
print(m.key("Space"))
print(m.preedit())
print(m.key("Enter"), m.empty())
typed(m, "kanji")
m.key("Space")
print(m.preedit())
m.key("Space")
print(m.preedit())
print(m.key("Enter"))
typed(m, "ro-maji")
m.key("Tab")
print(m.preedit())
m.reset()
typed(m, "kya")
typed(m, "ltu")
print(m.preedit())
m.reset()
m.katakana = true
typed(m, "konpyu-ta")
print(m.preedit())
print(m.commit())
m.katakana = false
typed(m, "ab")
m.key("Backspace")
print(m.preedit())
print(m.key("Enter"))
print(m.key("Enter"))
m.on = false
print(m.text("a"))
# a dictionary loaded in slices
let m3 = ime.Ime()
m3.on = true
m3.load_start("; comment\nてすと /テスト/試験;note/\nてすとけーす /テストケース/\nabc /skip/\n")
print(m3.loading())
print(m3.load_step(1))
print(m3.progress() < 100)
print(m3.load_step(10))
print(m3.loading())
print(m3.progress())
typed(m3, "tesuto")
m3.key("Space")
print(m3.preedit())
m3.key("Space")
print(m3.preedit())
