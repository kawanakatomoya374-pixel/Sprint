# examples/love/breakout played by a script
import lovelua
import love
import typed
import wav
let n_bricks = []
func shot(n, c):
    if n in [2, 170]:
        n_bricks.append([c.argb(470, 85 + 24 * i) & 0xffffff for i in range(5)])
lovelua.play("examples/love/breakout", {backend: "headless", frames: 170, on_frame: shot, events: {3: [{"type": "key_down", "key": "space"}],
    20: [{"type": "key_down", "key": "right"}], 45: [{"type": "key_up", "key": "right"}]}})
print(n_bricks)
let G = lovelua.api["graphics"]
print(G["getWidth"](), G["getHeight"]())
love.files.mem["a.wav"] = wav.encode(typed.i16(4410), 44100, 1)
print(love.audio.newSource("a.wav", "static").getDuration(), love.sound.newDecoder("a.wav").getChannelCount())
