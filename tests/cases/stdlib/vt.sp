import vt
import typed

# the terminal emulator: what a program writes, and the grid it leaves
func screen(t, s):
    vt.feed(t, s)
    return vt.dump(t)

let t = vt.new(20, 5, 100)
print(vt.size(t), vt.cursor(t))
# text, CR LF, backspace
print(screen(t, "hello\r\nworld\x08\x08XY").replace("\n", "|"))
print(vt.cursor(t))
# cursor movement and clearing: CUP, EL, ED
vt.feed(t, "\x1b[2J\x1b[3;5Hmid\x1b[1;1Htop\x1b[K")
print(vt.dump(t).replace("\n", "|"))
vt.feed(t, "\x1b[3;1H\x1b[2K\x1b[1J")
print(vt.dump(t).replace("\n", "|"))
# SGR colours: the runs of a row
vt.feed(t, "\x1b[2J\x1b[H\x1b[31mred\x1b[0m \x1b[1;44mbold on blue\x1b[0m \x1b[38;2;10;20;30mtrue\x1b[38;5;196m256")
for r in vt.row(t, 0, 0):
    print(r)
# autowrap and deferred wrap at the last column
let w = vt.new(5, 3, 0)
print(screen(w, "abcdefgh").replace("\n", "|"), vt.cursor(w))
print(screen(w, "\r\n12345").replace("\n", "|"), vt.cursor(w))
# scrolling: the first line goes to the scrollback
let s = vt.new(6, 3, 10)
vt.feed(s, "one\r\ntwo\r\nthree\r\nfour\r\nfive")
print(vt.dump(s).replace("\n", "|"), vt.scrollback(s))
print(vt.row(s, 0, 0), vt.row(s, 0, 2)[0][0])
# a scroll region: only the lines inside it scroll
let g = vt.new(6, 5, 0)
vt.feed(g, "\x1b[2J\x1b[Hhead\x1b[2;4r\x1b[2;1Ha\r\nb\r\nc\r\nd\x1b[5;1Hfoot")
print(vt.dump(g).replace("\n", "|"))
# insert / delete characters and lines
let e = vt.new(10, 4, 0)
vt.feed(e, "abcdef\x1b[1;3H\x1b[2@XY")
print(vt.dump(e).replace("\n", "|"))
vt.feed(e, "\x1b[1;3H\x1b[3P")
print(vt.dump(e).replace("\n", "|"))
vt.feed(e, "\x1b[2;1Hline2\x1b[3;1Hline3\x1b[2;1H\x1b[L")
print(vt.dump(e).replace("\n", "|"))
vt.feed(e, "\x1b[M")
print(vt.dump(e).replace("\n", "|"))
# the alternate screen keeps the main screen
let a = vt.new(8, 3, 0)
vt.feed(a, "main")
vt.feed(a, "\x1b[?1049h\x1b[Halt")
print(vt.dump(a).replace("\n", "|"), vt.modes(a)[2])
vt.feed(a, "\x1b[?1049l")
print(vt.dump(a).replace("\n", "|"), vt.modes(a)[2])
# wide characters take two cells; UTF-8 split across feeds
let u = vt.new(10, 2, 0)
vt.feed(u, typed.u8([97, 230, 151]))          # "a" and the first two bytes of a CJK character
vt.feed(u, typed.u8([165, 98]))               # its last byte, then "b"
print(vt.dump(u).replace("\n", "|"), vt.cursor(u)[0])
print(vt.row(u, 0, 0))
# replies: device status report and device attributes
let q = vt.new(10, 4, 0)
vt.feed(q, "\x1b[3;4H")
print(vt.feed(q, "\x1b[6n").to_array())
print(vt.feed(q, "\x1b[5n").to_array())
# modes: application cursor keys, bracketed paste, cursor visibility, the title
vt.feed(q, "\x1b[?1h\x1b[?2004h\x1b[?25l\x1b]0;my title\x07")
print(vt.modes(q), vt.cursor(q)[2], vt.title(q))
# line drawing characters
let d = vt.new(6, 2, 0)
vt.feed(d, "\x1b(0lqk\x1b(B x")
print(vt.dump(d).replace("\n", "|"))
# resize keeps the content
vt.resize(t, 30, 8)
print(vt.size(t))
vt.free(t)
