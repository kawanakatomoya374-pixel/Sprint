# ---- love.sound and love.audio: the work is done by _snd (lib_snd.c) --------------------------------------------------------------------------
let snd_at = 0.0            # up to when the sources have been moved on; with a sound card they go by themselves
let snd_card = nil          # nil: nothing has been played yet
let sounding = []           # the Sources that had a voice when last looked at
let effects = {}            # name -> [slot, what it was set to]
let ears = {volume: 1.0, position: [0.0, 0.0, 0.0], velocity: [0.0, 0.0, 0.0], orientation: [0.0, 0.0, -1.0, 0.0, 1.0, 0.0], doppler: 1.0, model: "inverseclamped"}
let warned = {}
const SOUND_KIND = {"wav": 0, "flac": 1, "ogg": 2, "oga": 2, "ogv": 2, "mp3": 3}
const SOUND_ERROR = ["Could not open WAVE", "Could not load FLAC file", "Could not read Ogg bitstream", "Could not read mp3 data."]
const TRACKED = ["699", "abc", "amf", "ams", "dbm", "dmf", "dsm", "far", "it", "j2b", "mdl", "med", "mid", "mod", "mt2", "mtm", "okt", "patm", "psm", "s3m", "stm", "ult", "umx", "xm"]
const MONO_ONLY = "This spatial audio functionality is only available for mono Sources. Ensure the Source is not multi-channel before calling this function."

# "LOVE - Warning: ..." the first time something out of date is used
func deprecated(what, name, how, instead):
    if not lua_mode or name in warned or not warnings_on:
        return
    warned[name] = true
    let at = _love.where(3)
    print("LOVE - Warning: " .. (at ?? "") .. "Using deprecated " .. what .. " " .. name .. " (" .. how .. " " .. instead .. ")")
func need_bool(v, i, fn):
    if type(v) != "bool":
        fail(f"bad argument #{i} to '{fn}' (boolean expected, got {got(v)})")
func need_name(v, i, fn):          # numbers will do, as everywhere in Lua's C functions
    if type(v) == "int" or type(v) == "float":
        return to_string(v)
    need_type(v, "string", i, fn)
    return v
func names_of(t):
    let l = [k for k, v in t]
    l.sort()
    return listed(l)
func f64s(v):
    let t = typed.f64(len(v))
    for i in range(len(v)):
        t[i] = v[i]
    return t
func snd_sync():
    let t = now()
    if snd_card != true and t > snd_at:
        _snd.tick(t - snd_at)
    snd_at = t

export class SoundData extends Data:
    let data = nil                # typed.i16, or typed.u8 for 8 bits
    let rate = 44100
    let bits = 16
    let channels = 2
    let top = 32767
    override func init(self, data, rate, bits, channels):
        self.data = data
        self.rate = rate
        self.bits = bits
        self.channels = channels
        self.top = 32767 if bits == 16 else 127
    override func bytes_(self):
        return self.data if self.bits == 8 else _snd.cast(self.data, false)
    func place(self, i, c, fn):
        if type(i) != "int":
            if type(i) != "float":
                fail(f"bad argument #1 to SoundData:{fn} (expected number)")
            i = mth.floor(i)
        if c != nil:
            if type(c) != "int" and type(c) != "float":
                fail(f"bad argument #2 to SoundData:{fn} (expected number)")
            if c < 1 or c > self.channels:
                fail(f"Attempt to {fn[0:3]} sample {'to' if fn == 'setSample' else 'from'} out-of-range channel!".replace("sample to", "sample from"))
            i = i * self.channels + to_int(c) - 1
        if i < 0 or i >= len(self.data):
            fail(f"Attempt to {fn[0:3]} out-of-range sample!")
        return i
    func setSample(self, i, a = nil, b = nil):
        let v = a if b == nil else b
        if type(v) != "int" and type(v) != "float":
            fail("bad argument #2 to SoundData:setSample (expected number)")
        let at = self.place(i, nil if b == nil else a, "setSample")
        if self.bits == 16:
            v = v * 32767.0
            if v >= -32768.0 and v < 32768.0:
                self.data[at] = to_int(v)
            else:                   # the low 16 bits, like a cast in C
                let k = to_int(v) & 65535 if v > -2147483649.0 and v < 2147483648.0 else 0
                self.data[at] = k - 65536 if k >= 32768 else k
        else:
            v = v * 127.0 + 128.0
            self.data[at] = to_int(v) & 255 if v > -2147483649.0 and v < 2147483648.0 else 0
    func getSample(self, i = nil, c = nil):
        let d = self.data
        let at = i if c == nil and type(i) == "int" and i >= 0 and i < len(d) else self.place(i, c, "getSample")
        return d[at] / 32767.0 if self.bits == 16 else (d[at] - 128) / 127.0
    func getSampleCount(self):
        return len(self.data) // self.channels
    override func getSize(self):
        return len(self.data) * (self.bits // 8)
    func getSampleRate(self):
        return self.rate
    func getBitDepth(self):
        return self.bits
    func getChannelCount(self):
        return self.channels
    func getChannels(self):
        deprecated("method", "SoundData:getChannels", "renamed to", "SoundData:getChannelCount")
        return self.channels
    func getDuration(self):
        return f32(self.getSize() / (self.channels * self.rate * self.bits // 8))
    override func clone(self):
        return SoundData(self.data.copy(), self.rate, self.bits, self.channels)
    override func kinds(self):
        return ["SoundData", "Data", "Object"]
func sound_of(bytes, rate, bits, channels):
    return SoundData(_snd.cast(bytes, true) if bits == 16 else bytes, rate, bits, channels)

export class Decoder extends Base:
    let h = nil
    let facts = []
    func init(self, h):
        self.h = h
        self.facts = h.info()
    func getDuration(self):
        return self.facts[3] / (self.facts[0] * 1.0) if self.facts[3] >= 0 else -1
    func getSampleRate(self):
        return self.facts[0]
    func getChannelCount(self):
        return self.facts[1]
    func getChannels(self):
        deprecated("method", "Decoder:getChannels", "renamed to", "Decoder:getChannelCount")
        return self.facts[1]
    func getBitDepth(self):
        return self.facts[2]
    func decode(self):
        let b = self.h.decode()
        return sound_of(b, self.facts[0], self.facts[2], self.facts[1]) if b != nil else nil
    func seek(self, t = nil):
        need_number(t, 1, "seek")
        if t < 0:
            fail("bad argument #1 to 'seek' (can't seek to a negative position)")
        self.h.seek(t)
    func clone(self):
        return Decoder(self.h.clone())
    override func kinds(self):
        return ["Decoder", "Object"]
func s_newDecoder(what = nil, size = nil):
    let b = nil
    let name = ""
    if type(what) == "string":
        if not files.has(what):
            fail("Could not open file " .. what .. ". Does not exist.")
        b = files.bytes(what)
        name = what
    elif is_instance(what, File):
        b = files.bytes(what.name)
        name = what.name
    elif is_instance(what, FileData):
        b = what.bytes_()
        name = what.name
    else:
        fail("bad argument #1 to 'newDecoder' (filename, File, or FileData expected)")
    let ext = extension(name).lower()
    let h = _snd.open(_ldata.bytes(b), SOUND_KIND[ext], to_int(size ?? 16384)) if ext not in TRACKED else nil
    if h == nil:
        fail("Could not load file with ModPlug." if ext in TRACKED else SOUND_ERROR[SOUND_KIND[ext]] if ext in SOUND_KIND else
            "Failed to determine file type:\nCould not load file with ModPlug.\nCould not read mp3 data.\nCould not read Ogg bitstream\nCould not open WAVE\nCould not load FLAC file\n")
    return Decoder(h)
func s_newSoundData(a = nil, rate = nil, bits = nil, channels = nil):
    if type(a) != "int" and type(a) != "float":
        let d = a if is_instance(a, Decoder) else s_newDecoder(a)
        return sound_of(_snd.samples(d.h), d.facts[0], d.facts[2], d.facts[1])
    let n = to_int(a)
    rate = to_int(rate ?? 44100)
    bits = to_int(bits ?? 16)
    channels = to_int(channels ?? 2)
    if n <= 0:
        fail(f"Invalid sample count: {n}")
    if rate <= 0:
        fail(f"Invalid sample rate: {rate}")
    if bits != 8 and bits != 16:
        fail(f"Invalid bit depth: {bits}")
    if channels <= 0:
        fail(f"Invalid channel count: {channels}")
    let d = typed.i16(n * channels) if bits == 16 else typed.u8(n * channels)
    if bits == 8:
        d.fill(128)
    return SoundData(d, rate, bits, channels)
export const sound = {newSoundData: s_newSoundData, newDecoder: s_newDecoder}

const FILTERS = {"lowpass": ["highgain"], "highpass": ["lowgain"], "bandpass": ["lowgain", "highgain"]}
# each effect's own settings with their defaults and limits, in the order of snd_fx.inc
const EFFECT = {
    "reverb": [["gain", 0.32, 0.0, 1.0], ["highgain", 0.89, 0.0, 1.0], ["density", 1.0, 0.0, 1.0], ["diffusion", 1.0, 0.0, 1.0], ["decaytime", 1.49, 0.1, 20.0], ["decayhighratio", 0.83, 0.1, 2.0],
        ["earlygain", 0.05, 0.0, 3.16], ["earlydelay", 0.007, 0.0, 0.3], ["lategain", 1.26, 0.0, 10.0], ["latedelay", 0.011, 0.0, 0.1], ["roomrolloff", 0.0, 0.0, 10.0], ["airabsorption", 0.994, 0.892, 1.0], ["highlimit", 1.0, 0.0, 1.0]],
    "chorus": [["waveform", 1.0, 0.0, 1.0], ["phase", 90.0, -180.0, 180.0], ["rate", 1.1, 0.0, 10.0], ["depth", 0.1, 0.0, 1.0], ["feedback", 0.25, -1.0, 1.0], ["delay", 0.016, 0.0, 0.016]],
    "distortion": [["gain", 0.05, 0.01, 1.0], ["edge", 0.2, 0.0, 1.0], ["lowcut", 8000.0, 80.0, 24000.0], ["center", 3600.0, 80.0, 24000.0], ["bandwidth", 3600.0, 80.0, 24000.0]],
    "echo": [["delay", 0.1, 0.0, 0.207], ["tapdelay", 0.1, 0.0, 0.404], ["damping", 0.5, 0.0, 0.99], ["feedback", 0.5, 0.0, 1.0], ["spread", -1.0, -1.0, 1.0]],
    "flanger": [["waveform", 1.0, 0.0, 1.0], ["phase", 0.0, -180.0, 180.0], ["rate", 0.27, 0.0, 10.0], ["depth", 1.0, 0.0, 1.0], ["feedback", -0.5, -1.0, 1.0], ["delay", 0.002, 0.0, 0.004]],
    "ringmodulator": [["waveform", 0.0, 0.0, 3.0], ["frequency", 440.0, 0.0, 8000.0], ["highcut", 800.0, 0.0, 24000.0]],
    "compressor": [["enable", 1.0, 0.0, 1.0]],
    "equalizer": [["lowgain", 1.0, 0.126, 7.943], ["lowcut", 200.0, 50.0, 800.0], ["lowmidgain", 1.0, 0.126, 7.943], ["lowmidfrequency", 500.0, 200.0, 3000.0], ["lowmidbandwidth", 1.0, 0.01, 1.0],
        ["highmidgain", 1.0, 0.126, 7.943], ["highmidfrequency", 3000.0, 1000.0, 8000.0], ["highmidbandwidth", 1.0, 0.01, 1.0], ["highgain", 1.0, 0.126, 7.943], ["highcut", 6000.0, 4000.0, 16000.0]]}
const EFFECT_NO = {"reverb": 1, "chorus": 2, "distortion": 3, "echo": 4, "flanger": 5, "ringmodulator": 6, "compressor": 7, "equalizer": 8}
const WAVES = ["sine", "triangle", "sawtooth", "square"]
const AUDIO_MODELS = ["none", "inverse", "inverseclamped", "linear", "linearclamped", "exponent", "exponentclamped"]
# a table of settings, checked: {name: value} with single-precision numbers
func settings_of(t, i, fn, what, kinds, names):
    if type(t) != "table":
        fail(f"bad argument #{i} to '{fn}' (table expected, got {got(t)})")
    let kind = t["type"]
    if kind == nil:
        fail(f"{what} type not specificed.")
    one_of(what.lower() .. " type", kind, kinds)
    let out = {"type": kind}
    for k, v in t:
        if k == "type":
            continue
        if k != "volume" and k not in names[kind]:
            fail(f"Invalid '{kind}' Effect parameter: {k}")
        let want = "string" if k == "waveform" else "boolean" if k in ["enable", "highlimit"] else "number"
        if want == "number" and type(v) == "string":
            try:
                v = to_float(v)
            catch e:
                pass
        let is_number = type(v) == "int" or type(v) == "float"
        if want == "number" and not is_number or want == "boolean" and type(v) != "bool" or want == "string" and type(v) != "string" and not is_number:
            fail(f"Bad parameter type for {kind} {k}: {want} expected, got no value")
        if want == "string" and v not in WAVES:
            fail(f"Invalid waveform type: {v}")
        out[k] = f32(v) if want == "number" else v
    return out
func copied(t, into = nil):
    let out = into if type(into) == "table" else {}
    for k, v in t:
        out[k] = v
    return out
func clamped(v, a, b):
    return min2(max2(v, a), b)
# [kind, gain, low, high] for _snd
func filter_of(f):
    if f == nil:
        return [0, 1.0, 1.0, 1.0]
    return [{"lowpass": 1, "highpass": 2, "bandpass": 3}[f["type"]], clamped(f["volume"] ?? 1.0, 0.0, 1.0), clamped(f["lowgain"] ?? 1.0, 0.0, 1.0), clamped(f["highgain"] ?? 1.0, 0.0, 1.0)]

export class Source extends Base:
    let h = nil
    let mode = "static"
    let rate = 0
    let channels = 1
    let length = 0.0
    let own = {}
    let filter = nil
    let full = false
    let sends = {}                # name -> [the source's own slot, filter]
    func init(self, h, mode, rate, channels, length):
        self.h = h
        self.mode = mode
        self.rate = rate
        self.channels = channels
        self.length = length
        let turn = f32(360 * f32(3.141592653589793 / 180.0))
        self.own = {volume: 1.0, pitch: 1.0, limits: [0.0, 1.0], position: [0.0, 0.0, 0.0], velocity: [0.0, 0.0, 0.0], direction: [0.0, 0.0, 0.0], cone: [turn, turn, 0.0, 1.0],
            distances: [1.0, 3.4028234663852886e38], rolloff: 1.0, air: 0.0, relative: false, loop: false}
        self.sends = {}
    func mono(self):
        if self.channels > 1:
            fail(MONO_ONLY)
    func play(self):
        a_card()
        snd_sync()
        let ok = self.h.play()
        if ok and self not in sounding:
            sounding.append(self)
        return ok
    func pause(self):
        snd_sync()
        self.h.pause()
    func stop(self):
        snd_sync()
        self.h.stop()
    func isPlaying(self):
        snd_sync()
        return self.h.playing()
    func unit(self, u):
        if u != nil:
            one_of("time unit", u, ["seconds", "samples"])
        return u == "samples"
    func seek(self, t = nil, u = nil):
        need_number(t, 1, "seek")
        if t < 0:
            fail("bad argument #1 to 'seek' (can't seek to a negative position)")
        let samples = self.unit(u)
        snd_sync()
        self.h.seek(t, samples)
    func tell(self, u = nil):
        let samples = self.unit(u)
        snd_sync()
        return self.h.tell(samples)
    func getDuration(self, u = nil):
        let samples = self.unit(u)
        let n = self.length
        if self.mode == "queue":
            snd_sync()
            n = self.h.length() / (self.rate * 1.0)
        return n * self.rate if samples else n
    func setLooping(self, on = nil):
        need_bool(on, 1, "setLooping")
        if self.mode == "queue":
            fail("Queueable Sources can not be looped.")
        self.own.loop = on
        snd_sync()
        self.h.loop(on)
    func isLooping(self):
        return self.own.loop
    func setVolume(self, v = nil):
        need_number(v, 1, "setVolume")
        self.own.volume = f32(v)
        snd_sync()
        self.h.set(1, f64s([v]))
    func getVolume(self):
        return self.own.volume
    func setPitch(self, p = nil):
        need_number(p, 1, "setPitch")
        if p != p:
            fail("Pitch cannot be NaN.")
        if p <= 0 or p > 1.7976931348623157e308:
            fail("Pitch has to be non-zero, positive, finite number.")
        snd_sync()
        self.own.pitch = f32(p)
        self.h.set(0, f64s([p]))
    func getPitch(self):
        return self.own.pitch
    func setVolumeLimits(self, a = nil, b = nil):
        need_numbers([a, b], 1, "setVolumeLimits")
        if a < 0 or a > 1 or b < 0 or b > 1:
            fail(f"Invalid volume limits: [{short(a)}:{short(b)}]. Must be in [0:1]")
        self.own.limits = [f32(a), f32(b)]
        snd_sync()
        self.h.set(2, f64s([a, b]))
    func getVolumeLimits(self):
        return self.own.limits.copy()
    func triple(self, k, name, fn, x, y, z):
        need_numbers([x, y, z ?? 0], 1, fn)
        self.mono()
        self.own[name] = [f32(x), f32(y), f32(z ?? 0)]
        snd_sync()
        self.h.set(k, f64s(self.own[name]))
    func own_list(self, name):
        self.mono()
        return self.own[name].copy()
    func setPosition(self, x = nil, y = nil, z = nil):
        self.triple(3, "position", "setPosition", x, y, z)
    func getPosition(self):
        return self.own_list("position")
    func setVelocity(self, x = nil, y = nil, z = nil):
        self.triple(4, "velocity", "setVelocity", x, y, z)
    func getVelocity(self):
        return self.own_list("velocity")
    func setDirection(self, x = nil, y = nil, z = nil):
        self.triple(5, "direction", "setDirection", x, y, z)
    func getDirection(self):
        return self.own_list("direction")
    func setCone(self, inner = nil, outer = nil, volume = nil, high = nil):
        need_numbers([inner, outer, volume ?? 0, high ?? 1], 1, "setCone")
        self.mono()
        let a = to_int(f32(f32(inner) * f32(180.0 / 3.141592653589793)))
        let b = to_int(f32(f32(outer) * f32(180.0 / 3.141592653589793)))
        self.own.cone = [f32(a * f32(3.141592653589793 / 180.0)), f32(b * f32(3.141592653589793 / 180.0)), f32(volume ?? 0), f32(high ?? 1)]
        snd_sync()
        self.h.set(6, f64s([a, b, volume ?? 0, high ?? 1]))
    func getCone(self):
        return self.own_list("cone")
    func setRelative(self, on = nil):
        need_bool(on, 1, "setRelative")
        self.mono()
        self.own.relative = on
        snd_sync()
        self.h.set(7, f64s([1 if on else 0]))
    func isRelative(self):
        self.mono()
        return self.own.relative
    func setAttenuationDistances(self, a = nil, b = nil):
        need_numbers([a, b], 1, "setAttenuationDistances")
        if a < 0 or b < 0:
            fail(f"Invalid distances: {short(a)}, {short(b)}. Must be > 0")
        self.mono()
        self.own.distances = [f32(a), min2(f32(b), 3.4028234663852886e38)]
        snd_sync()
        self.h.set(8, f64s(self.own.distances))
    func getAttenuationDistances(self):
        return self.own_list("distances")
    func setRolloff(self, v = nil):
        need_number(v, 1, "setRolloff")
        if v < 0:
            fail(f"Invalid rolloff: {short(v)}. Must be > 0.")
        self.mono()
        self.own.rolloff = f32(v)
        snd_sync()
        self.h.set(9, f64s([v]))
    func getRolloff(self):
        self.mono()
        return self.own.rolloff
    func setAirAbsorption(self, v = nil):
        need_number(v, 1, "setAirAbsorption")
        if v < 0:
            fail(f"Invalid air absorption factor: {short(v)}. Must be > 0.")
        self.mono()
        self.own.air = f32(v)
        snd_sync()
        self.h.set(10, f64s([v]))
    func getAirAbsorption(self):
        self.mono()
        return self.own.air
    func setFilter(self, t = nil):
        self.filter = settings_of(t, 1, "setFilter", "Filter", ["lowpass", "highpass", "bandpass"], FILTERS) if t != nil else nil
        snd_sync()
        self.h.filter(...filter_of(self.filter))
        return true
    func getFilter(self, into = nil):
        return copied(self.filter, into) if self.filter != nil else nil
    func setEffect(self, name = nil, t = nil):
        name = need_name(name, 1, "setEffect")
        if t == false:
            if name not in self.sends:
                return false
            self.h.send(self.sends[name][0], -1, 0, 1.0, 1.0, 1.0)
            delete(self.sends, name)
            return true
        let f = settings_of(t, 2, "setEffect", "Filter", ["lowpass", "highpass", "bandpass"], FILTERS) if t != nil and t != true else nil
        if name not in effects:
            return false
        let slot = self.sends[name][0] if name in self.sends else 0
        if name not in self.sends:
            let used = [v[0] for k, v in self.sends]
            while slot in used:
                slot += 1
            if slot >= 6 or self.full:
                return false
        snd_sync()
        self.sends[name] = [slot, f]
        self.h.send(slot, effects[name][0], ...filter_of(f))
        return true
    func getEffect(self, name = nil, into = nil):
        name = need_name(name, 1, "getEffect")
        if name not in self.sends:
            return false
        return [true, copied(self.sends[name][1], into)] if self.sends[name][1] != nil else true
    func getActiveEffects(self):
        return names_of(self.sends)
    func getFreeBufferCount(self):
        snd_sync()
        return self.h.free()
    func queue(self, d = nil, a = nil, n = nil, ...more):
        if not is_instance(d, SoundData):
            fail(f"bad argument #1 to 'queue' (SoundData or lightuserdata expected, got {got(d)})")
        let from_ = to_int(a) if n != nil else 0
        let count = to_int(n) if n != nil else to_int(a) if a != nil else d.getSize()
        if from_ < 0 or count < 0 or count > d.getSize() - from_:
            fail("Data region out of bounds.")
        if self.mode != "queue":
            fail("Only queueable Sources can be queued with sound data.")
        let size = self.own.bits // 8 * self.channels
        if d.rate != self.rate or d.bits != self.own.bits or d.channels != self.channels:
            fail("Queued sound data must have same format as sound Source.")
        if count % size != 0:
            fail(f"Data length must be a multiple of sample size ({size} bytes).")
        snd_sync()
        return self.h.queue(d.bytes_(), from_, count)
    func getChannelCount(self):
        return self.channels
    func getChannels(self):
        deprecated("method", "Source:getChannels", "renamed to", "Source:getChannelCount")
        return self.channels
    func getType(self):
        return self.mode
    func clone(self):
        let s = Source(self.h.clone(), self.mode, self.rate, self.channels, self.length)
        for k, v in self.own:
            s.own[k] = v
        s.filter = self.filter
        for k, v in self.sends:
            s.sends[k] = v
            s.full = true               # LÖVE's copy of a source with an effect takes no others
        return s
    override func kinds(self):
        return ["Source", "Object"]
func short(v):
    return _love.brief(v)
# a real card is looked for when the first sound is to be heard, and only by programs that have a window
func a_card():
    if snd_card != nil:
        return
    snd_card = false
    snd_at = now()
    if real:
        try:
            snd_card = _snd.device()
        catch e:
            snd_card = false
func a_heard():      # the Sources with a voice
    snd_sync()
    sounding = [s for s in sounding if s.h.valid()]
    return sounding
func a_newSource(what = nil, mode = nil):
    if is_instance(what, SoundData):
        if what.channels not in [1, 2, 6, 8]:
            fail(f"{what.channels}-channel Sources with {what.bits} bits per sample are not supported.")
        return Source(_snd.source(what.bytes_(), what.rate, what.bits, what.channels, 0), "static", what.rate, what.channels, what.getSampleCount() / (what.rate * 1.0))
    if not is_instance(what, Decoder):
        need_type(mode, "string", 2, "newSource")
        one_of("source type", mode, ["static", "stream", "queue"])
        if mode == "queue":
            fail("Cannot create queueable sources using newSource. Use newQueueableSource instead.")
        if type(what) != "string" and not is_instance(what, File) and not is_instance(what, FileData):
            fail(f"bad argument #1 to 'newSource' (Decoder or SoundData expected, got {got(what)})")
        what = s_newDecoder(what)
        if mode == "static":
            return a_newSource(s_newSoundData(what))
    let f = what.facts
    if f[1] not in [1, 2, 6, 8]:
        fail(f"{f[1]}-channel Sources with {f[2]} bits per sample are not supported.")
    return Source(_snd.source(what.h, 0, 0, 0, 0), "stream", f[0], f[1], what.getDuration())
func a_newQueueable(rate = nil, bits = nil, channels = nil, buffers = nil):
    need_numbers([rate, bits, channels, buffers ?? 0], 1, "newQueueableSource")
    if bits != 8 and bits != 16 or channels not in [1, 2, 6, 8]:
        fail(f"{to_int(channels)}-channel Sources with {to_int(bits)} bits per sample are not supported.")
    let s = Source(_snd.source(nil, to_int(rate), to_int(bits), to_int(channels), to_int(buffers ?? 0)), "queue", to_int(rate), to_int(channels), 0.0)
    s.own.bits = to_int(bits)
    return s
# the Sources of play(a, b, ...) or play({a, b, ...})
func a_given(list, fn):
    let l = list
    if len(l) == 1 and (type(l[0]) == "table" or type(l[0]) == "array"):
        l = _love.list(l[0])
        for s in l:
            if not is_instance(s, Source):
                fail(f"bad argument #{len(list) + 2} to '{fn}' (Source expected, got {got(s)})")
        return l
    for i, s in l:
        if not is_instance(s, Source):
            fail(f"bad argument #{i + 1} to '{fn}' (Source expected, got {got(s)})")
    return l
func a_play(...list):
    if len(list) == 0:
        fail("bad argument #1 to 'play' (Source expected, got no value)")
    let ok = true
    for s in a_given(list, "play"):
        ok = s.play() and ok
    return ok
func a_stop(...list):
    for s in a_given(list, "stop") if len(list) > 0 else a_heard().copy():
        s.stop()
func a_pause(...list):
    if len(list) > 0:
        for s in a_given(list, "pause"):
            s.pause()
        return nil
    let l = [s for s in a_heard() if s.h.playing()]
    for s in l:
        s.h.pause()
    return listed(l)
func ears_set(k, name, fn, v):
    need_numbers(v, 1, fn)
    snd_sync()
    ears[name] = [f32(x) for x in v]
    _snd.listener(k, f64s(ears[name]))
func a_setVolume(v = nil):
    need_number(v, 1, "setVolume")
    if v >= 0:
        snd_sync()
        ears.volume = f32(v)
        _snd.listener(0, f64s([v]))
func a_setDoppler(v = nil):
    need_number(v, 1, "setDopplerScale")
    if v >= 0:
        snd_sync()
        ears.doppler = f32(v)
        _snd.listener(4, f64s([v]))
func a_setModel(m = nil):
    need_type(m, "string", 1, "setDistanceModel")
    one_of("distance model", m, AUDIO_MODELS)
    snd_sync()
    ears.model = m
    _snd.listener(5, f64s([[i for i, n in AUDIO_MODELS if n == m][0]]))
func a_setEffect(name = nil, t = nil):
    snd_sync()
    name = need_name(name, 1, "setEffect")
    if t == nil or t == false:
        if name not in effects:
            return false
        _snd.effect(effects[name][0], 0, 0.0, typed.f64(16))
        delete(effects, name)
        return true
    let names = {}
    for k, v in EFFECT:
        names[k] = [p[0] for p in v]
    let e = settings_of(t, 2, "setEffect", "Effect", ["reverb", "chorus", "distortion", "echo", "flanger", "ringmodulator", "compressor", "equalizer"], names)
    let slot = effects[name][0] if name in effects else 0
    if name not in effects:
        let used = [v[0] for k, v in effects]
        while slot in used:
            slot += 1
        if slot >= 64:
            return false
    effects[name] = [slot, e]
    let p = typed.f64(16)
    for i, d in EFFECT[e["type"]]:
        let v = e[d[0]]
        if d[0] == "waveform":
            v = [k for k, w in WAVES if w == v][0] if v != nil else nil
        elif type(v) == "bool":
            v = 1.0 if v else 0.0
        p[i] = clamped((v ?? d[1]) * 1.0, d[2], d[3])
    _snd.effect(slot, EFFECT_NO[e["type"]], clamped(e["volume"] ?? 1.0, 0.0, 1.0), p)
    return true
func a_getEffect(name = nil, into = nil):
    name = need_name(name, 1, "getEffect")
    return copied(effects[name][1], into) if name in effects else nil
func a_count():
    snd_sync()
    return _snd.voices()
func a_sourceCount():
    deprecated("function", "love.audio.getSourceCount", "renamed to", "love.audio.getActiveSourceCount")
    return a_count()
export const audio = {
    newSource: a_newSource, newQueueableSource: a_newQueueable, play: a_play, stop: a_stop, pause: a_pause, getActiveSourceCount: a_count, getSourceCount: a_sourceCount,
    setVolume: a_setVolume, getVolume: () => ears.volume, setPosition: (x = nil, y = nil, z = 0) => ears_set(1, "position", "setPosition", [x, y, z ?? 0]), getPosition: () => ears.position.copy(),
    setVelocity: (x = nil, y = nil, z = 0) => ears_set(2, "velocity", "setVelocity", [x, y, z ?? 0]), getVelocity: () => ears.velocity.copy(),
    setOrientation: (a = nil, b = nil, c = nil, d = nil, e = nil, f = nil) => ears_set(3, "orientation", "setOrientation", [a, b, c, d, e, f]), getOrientation: () => ears.orientation.copy(),
    setDopplerScale: a_setDoppler, getDopplerScale: () => ears.doppler, setDistanceModel: a_setModel, getDistanceModel: () => ears.model,
    setEffect: a_setEffect, getEffect: a_getEffect, getActiveEffects: () => names_of(effects), getMaxSceneEffects: () => 64, getMaxSourceEffects: () => 6, isEffectsSupported: () => true,
    setMixWithSystem: (on = nil) => false, getRecordingDevices: () => listed([])}
func close_sound():
    _snd.quiet()
    sounding = []
    effects = {}
    snd_card = nil if snd_card != true else true
