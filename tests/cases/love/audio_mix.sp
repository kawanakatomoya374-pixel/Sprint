# What the mixer makes of sources: loudness left and right by place, distance, filter and effect, measured in the recorded mix (_snd.record).
# The numbers without effects are those of OpenAL Soft within 0.1 dB
import _snd
import love
import math
love.open({backend: "headless"})
let A = love.audio
let tone = love.sound.newSoundData(22050, 22050, 16, 1)
for i in range(22050):
    tone.setSample(i, 0.5 * math.sin(i * 0.2))
let pair = love.sound.newSoundData(22050, 44100, 16, 2)
for i in range(22050):
    pair.setSample(i, 1, 0.4 * math.sin(i * 0.05))
    pair.setSample(i, 2, 0.1 * math.sin(i * 0.4))
func level(b, c, i0, i1):
    let sum = 0.0
    for i in range(i0, i1):
        let v = b[i * 4 + c * 2] + b[i * 4 + c * 2 + 1] * 256
        if v >= 32768:
            v -= 65536
        sum += v * v
    let r = math.sqrt(sum / (i1 - i0)) / 32768.0
    if r <= 0.00001:
        return "-"
    return math.round(200 * math.log(r) / math.log(10.0)) / 10.0
func hear(name, setup, data = tone):
    let s = A.newSource(data, "static")
    setup(s)
    _snd.record(true)
    s.play()
    _snd.tick(0.4)
    s.stop()
    _snd.tick(0.2)
    let b = _snd.record(false)
    print(name, level(b, 0, 2000, 17000), level(b, 1, 2000, 17000), "after", level(b, 0, 18000, 26000), level(b, 1, 18000, 26000))
hear("mono", (s) => nil)
hear("stereo", (s) => nil, pair)
hear("stereo, slower", (s) => s.setPitch(0.7), pair)
hear("faster", (s) => s.setPitch(1.5))
hear("half", (s) => s.setVolume(0.5))
hear("at most .25", (s) => s.setVolumeLimits(0, 0.25))
hear("right", (s) => s.setPosition(1, 0, 0))
hear("left", (s) => s.setPosition(-1, 0, 0))
hear("behind", (s) => s.setPosition(0, 0, 1))
hear("far right", (s) => s.setPosition(4, 0, 0))
func cone(s):
    s.setPosition(0, 0, -1)
    s.setDirection(0, 0, -1)
    s.setCone(1, 2, 0.4)
hear("cone", cone)
for m in ["none", "inverse", "linear", "linearclamped", "exponent", "exponentclamped"]:
    A.setDistanceModel(m)
    hear(m, (s) => [s.setPosition(3, 0, 0), s.setAttenuationDistances(1, 5), s.setRolloff(0.8)])
A.setDistanceModel("inverseclamped")
A.setPosition(1, 0, 0)
A.setOrientation(1, 0, 0, 0, 1, 0)
hear("listener turned", (s) => s.setPosition(1, 0, 1))
hear("relative", (s) => [s.setPosition(1, 0, 0), s.setRelative(true)])
A.setPosition(0, 0, 0)
A.setOrientation(0, 0, -1, 0, 1, 0)
hear("lowpass", (s) => s.setFilter({"type": "lowpass", "highgain": 0.1, "volume": 0.5}), pair)
hear("highpass", (s) => s.setFilter({"type": "highpass", "lowgain": 0.1}), pair)
for e in ["reverb", "chorus", "distortion", "echo", "flanger", "ringmodulator", "compressor", "equalizer"]:
    A.setEffect("x", {"type": e})
    func wet(s):
        s.setEffect("x")
        s.setFilter({"type": "lowpass", "volume": 0})
    hear(e, wet)
let q = A.newQueueableSource(22050, 16, 1, 3)
print([q.queue(tone, 0, 8820) for _ in range(4)], q.getFreeBufferCount(), q.getDuration())
q.play()
_snd.tick(0.3)
print(q.getFreeBufferCount(), math.round(q.tell() * 100) / 100.0, q.isPlaying())
_snd.tick(0.5)
print(q.getFreeBufferCount(), q.isPlaying(), A.getActiveSourceCount())
let l = A.newSource(tone, "static")
l.setLooping(true)
l.play()
_snd.tick(2.25)
print(l.isPlaying(), math.round(l.tell() * 100) / 100.0)
love.close_window()
print(l.isPlaying())
