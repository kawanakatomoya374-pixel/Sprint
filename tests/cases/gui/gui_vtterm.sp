import gui
import vt
import vtterm

# key_bytes: the bytes a key sends
func show(k, appcur = false):
    let b = vtterm.key_bytes(k, appcur)
    if b == nil:
        return "nil"
    let out = []
    for cp in b.codepoints():
        out.append("\\x" .. ("0" .. to_string(cp) if false else format_hex(cp)))
    return out.join("")

func format_hex(n):
    let d = "0123456789abcdef"
    return d.slice((n >> 4) & 15, ((n >> 4) & 15) + 1) .. d.slice(n & 15, (n & 15) + 1)

for k in ["Enter", "Backspace", "Tab", "Shift+Tab", "Escape", "Up", "Down", "Right", "Left", "Home", "End", "PageUp", "PageDown", "Delete", "Insert",
          "F1", "F4", "F5", "F12", "Ctrl+c", "Ctrl+d", "Ctrl+z", "Ctrl+[", "Ctrl+Space", "Alt+x", "Alt+Enter", "Ctrl+Alt+a", "Shift+Up", "Ctrl+Left", "Ctrl+Shift+Right", "Space", "Shift", "q"]:
    print(k, show(k))
print("appcur", show("Up", true), show("Home", true), show("Ctrl+Up", true))

# the widget: output goes into the emulator, typed keys come out through send, the size follows the window
let sent = []
let resized = []
let term = vtterm.PtyTerminal(200, 120, b => sent.append(b), (c, r) => resized.append([c, r]))
let app = gui.App(300, 200)
app.add(term)
term.set_size(200, 120)
app.relayout()
print(vt.size(term.id), term.cols, term.rows)
term.feed("hello\r\nworld")
print(vt.dump(term.id).replace("\n", "|"))
app.set_focus(term)
app.dispatch(gui.text("ls"))
app.dispatch(gui.key("Enter"))
app.dispatch(gui.key("Up"))
app.dispatch(gui.key("Ctrl+c"))
print(sent.map(b => show_str(b)))
func show_str(b):
    return b.replace("\r", "<CR>").replace("\x1b", "<ESC>").replace("\x03", "<^C>")
# the emulator's own reply (a cursor position report) goes to the program too
sent.clear()
term.feed("\x1b[6n")
print(len(sent), sent[0].to_array())
# application cursor keys follow the program's request
sent.clear()
term.feed("\x1b[?1h")
app.dispatch(gui.key("Up"))
print(sent.map(b => show_str(b)))
# bracketed paste
sent.clear()
app.clipboard = "pasted"
term.feed("\x1b[?2004h")
app.dispatch(gui.key("Ctrl+Shift+v"))
print(sent.map(b => show_str(b)))
# a drawn frame does not fail, and the window size change resizes the emulator and tells the program
app.draw()
term.set_size(300, 180)
app.relayout()
print(vt.size(term.id), resized)
# scrollback: Shift+PageUp moves back into the history
let t2 = vtterm.PtyTerminal(120, 60, b => nil, (c, r) => nil)
let app2 = gui.App(200, 100)
app2.add(t2)
t2.set_size(120, 60)
app2.relayout()
for i in range(30):
    t2.feed("line " .. to_string(i) .. "\r\n")
print(vt.scrollback(t2.id), t2.back)
app2.set_focus(t2)
app2.dispatch(gui.key("Shift+PageUp"))
print(t2.back > 0, t2.back)
app2.dispatch(gui.key("Shift+PageDown"))
print(t2.back)
app2.draw()
print(vt.row(t2.id, 0, 0)[0][0].trim())
