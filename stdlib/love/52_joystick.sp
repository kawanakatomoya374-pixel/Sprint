# ---- love.joystick: the devices come from _joy (or, headless, from events {type: "joystick", id, kind, ...} as _joy.poll gives them); gamepads by
# SDL's mapping strings -----------------------------------------------------------------------------------------------------------------------------
const HATS = {0: "c", 1: "u", 2: "r", 4: "d", 8: "l", 3: "ru", 6: "rd", 9: "lu", 12: "ld"}
const HAT_BITS = {"c": 0, "u": 1, "r": 2, "d": 4, "l": 8, "ru": 3, "rd": 6, "lu": 9, "ld": 12}
const PAD_AXES = ["leftx", "lefty", "rightx", "righty", "triggerleft", "triggerright"]
const PAD_BUTTONS = ["a", "b", "x", "y", "back", "guide", "start", "leftstick", "rightstick", "leftshoulder", "rightshoulder", "dpup", "dpdown", "dpleft", "dpright"]
const PLATFORM = "Windows" if sysm.platform == "windows" else "Mac OS X" if sysm.platform == "macos" else "Linux"
const PAD_ALL = PAD_AXES + PAD_BUTTONS
const SDL_NAME = {"triggerleft": "lefttrigger", "triggerright": "righttrigger"}

func pad_value(x):
    let v = f32(x / 32768.0)
    return 0.0 if v < 0.01 and v > -0.01 else -1.0 if v < -0.99 else 1.0 if v > 0.99 else v
# "guid,name,a:b0,leftx:a0,dpup:h0.1,..." -> [[kind of input, its number, hat bits or lowest value, highest value, name, axis?, lowest out, highest out], ...]
func pad_binds(map):
    let out = []
    for part in map.split(",").slice(2):
        let at = part.find(":")
        if at == nil or at <= 0:
            continue
        let to = part.slice(0, at)
        let from_ = part.slice(at + 1)
        let half = to[0]
        if half == 43 or half == 45:
            to = to.slice(1)
        to = {"lefttrigger": "triggerleft", "righttrigger": "triggerright"}[to] ?? to
        if to not in PAD_ALL:
            continue
        let axis = to in PAD_AXES
        let range_ = [0, 32767] if half == 43 or to.starts_with("trigger") else [0, -32768] if half == 45 else [-32768, 32767]
        let side = from_[0] if len(from_) > 0 else 0
        if side == 43 or side == 45:
            from_ = from_.slice(1)
        if len(from_) < 2:
            continue
        let turned = from_[len(from_) - 1] == 126
        if turned:
            from_ = from_.slice(0, len(from_) - 1)
        let kind = from_[0]
        let b = nil
        try:
            if kind == 97:
                let r = [0, 32767] if side == 43 else [0, -32768] if side == 45 else [-32768, 32767]
                b = ["axis", to_int(from_.slice(1)), r[1] if turned else r[0], r[0] if turned else r[1]]
            elif kind == 98:
                b = ["button", to_int(from_.slice(1)), 0, 0]
            elif kind == 104:
                let p = from_.slice(1).split(".")
                b = ["hat", to_int(p[0]), to_int(p[1]), 0]
        catch e:
            b = nil
        if b != nil:
            out.append(b + [to, axis, range_[0], range_[1]])
    return out

export class Joystick extends Base:
    let id = nil                  # of the device; nil: not connected
    let number = 0
    let facts = []                # name, guid, vendor, product, version, axes, buttons, hats, own mapping, can rumble
    let axes = []
    let down = []
    let hats = []
    let binds = nil               # nil: no gamepad
    let pad = {}                  # what the gamepad's axes and buttons are at
    let shake = [0.0, 0.0]
    let shake_end = nil
    func init(self, number):
        self.number = number
    func attach(self, id, facts):
        self.id = id
        self.facts = facts
        self.axes = [0 for _ in range(facts[5])]
        self.down = [false for _ in range(facts[6])]
        self.hats = [0 for _ in range(facts[7])]
        self.shake = [0.0, 0.0]
        self.remap()
    func remap(self):
        let m = mappings[self.facts[1]] ?? (self.facts[8] if self.facts[8] != "" else nil)
        self.binds = pad_binds(m) if m != nil else nil
        self.pad = {}
    func isConnected(self):
        return self.id != nil
    func getName(self):
        return self.facts[0]
    func getID(self):
        return [self.number, self.id]
    func getGUID(self):
        return self.facts[1]
    func getDeviceInfo(self):
        return [self.facts[2], self.facts[3], self.facts[4]] if self.id != nil else [0, 0, 0]
    func getAxisCount(self):
        return len(self.axes) if self.id != nil else 0
    func getButtonCount(self):
        return len(self.down) if self.id != nil else 0
    func getHatCount(self):
        return len(self.hats) if self.id != nil else 0
    func getAxis(self, i = nil):
        need_number(i, 1, "getAxis")
        i = to_int(i)
        return pad_value(self.axes[i - 1]) if self.id != nil and i >= 1 and i <= len(self.axes) else 0.0
    func getAxes(self):
        return [pad_value(v) for v in self.axes] if self.id != nil else []
    func getHat(self, i = nil):
        need_number(i, 1, "getHat")
        i = to_int(i)
        return HATS[self.hats[i - 1]] ?? "" if self.id != nil and i >= 1 and i <= len(self.hats) else ""
    func isDown(self, ...list):
        if len(list) == 0:
            need_number(nil, 1, "isDown")
        let l = _love.list(list[0]) if type(list[0]) == "table" or type(list[0]) == "array" else list
        for i, b in l:
            need_number(b, i + 1, "isDown")
            b = to_int(b)
            if self.id != nil and b >= 1 and b <= len(self.down) and self.down[b - 1]:
                return true
        return false
    func isGamepad(self):
        return self.binds != nil and self.id != nil
    func getGamepadAxis(self, name = nil):
        need_type(name, "string", 1, "getGamepadAxis")
        if name not in PAD_AXES:
            fail(f"Invalid gamepad axis: {name}")
        return pad_value(self.pad[name] ?? 0) if self.isGamepad() else 0.0
    func isGamepadDown(self, ...list):
        if len(list) == 0:
            need_type(nil, "string", 1, "isGamepadDown")
        let l = _love.list(list[0]) if type(list[0]) == "table" or type(list[0]) == "array" else list
        for i, b in l:
            need_type(b, "string", i + 1, "isGamepadDown")
            if b not in PAD_BUTTONS:
                fail(f"Invalid gamepad button: {b}")
        for b in l:
            if self.isGamepad() and self.pad[b] == true:
                return true
        return false
    func getGamepadMapping(self, name = nil):
        need_type(name, "string", 1, "getGamepadMapping")
        if name not in PAD_ALL:
            fail(f"Invalid gamepad axis/button: {name}")
        for b in self.binds ?? []:
            if b[4] == name and self.id != nil:
                return [b[0], b[1] + 1, HATS[b[2]]] if b[0] == "hat" else [b[0], b[1] + 1]
        return nil
    func getGamepadMappingString(self):
        return j_string(self.facts[1])
    func isVibrationSupported(self):
        return self.id != nil and self.facts[9]
    func setVibration(self, left = nil, right = nil, seconds = nil):
        if left == nil:
            left = 0
            right = 0
        need_numbers([left, right ?? 0, seconds ?? 0], 1, "setVibration")
        left = clamped(left, 0.0, 1.0)
        right = clamped(right ?? left, 0.0, 1.0)
        seconds = seconds ?? -1
        if not self.isVibrationSupported():
            return false
        let ok = _joy.rumble(self.id, to_int(left * 65535), to_int(right * 65535), -1 if seconds < 0 or seconds > 32 else to_int(seconds * 1000)) if real else true
        if ok:
            self.shake = [f32(left), f32(right)]
            self.shake_end = now() + seconds if seconds >= 0 else nil
        return ok
    func getVibration(self):
        if self.shake_end != nil and now() >= self.shake_end:
            self.shake = [0.0, 0.0]
        return self.shake.copy() if self.id != nil else [0.0, 0.0]
    func getConnectedIndex(self):
        for i, s in sticks:
            if s == self:
                return i + 1
        return nil
    # the gamepad's part of a change: out[name] = value, told as events
    func pad_change(self, kind, index, value):
        for b in self.binds ?? []:
            if b[0] != kind or b[1] != index:
                continue
            let name = b[4]
            let on = nil
            let v = 0
            if kind == "axis":
                let lo = b[2]
                let hi = b[3]
                if value < min2(lo, hi) or value > max2(lo, hi):
                    continue
                on = value >= lo + (hi - lo) / 2 if hi > lo else value <= lo + (hi - lo) / 2
                v = to_int(b[6] + (value - lo) * 1.0 / (hi - lo) * (b[7] - b[6]))
            else:
                on = value != 0 if kind == "button" else value & b[2] != 0 
                v = b[7] if on else 0
            if b[5]:
                if (self.pad[name] ?? 0) != v:
                    self.pad[name] = v
                    call("gamepadaxis", [self, name, pad_value(v)])
            elif (self.pad[name] ?? false) != on:
                self.pad[name] = on
                call("gamepadpressed" if on else "gamepadreleased", [self, name])
    override func kinds(self):
        return ["Joystick", "Object"]
# one event as _joy.poll gives it
func j_deliver(e):
    let [id, kind] = e
    if kind == "added":
        let s = nil
        for x in all_sticks:
            if x.id == nil and x.facts[1] == e[3] and s == nil:
                s = x
        if s == nil:
            s = Joystick(len(all_sticks) + 1)
            all_sticks.append(s)
        s.attach(id, e.slice(2))
        sticks.append(s)
        if s.binds != nil:
            pads_seen[s.facts[1]] = true
        call("joystickadded", [s])
        return
    let s = nil
    for x in sticks:
        if x.id == id:
            s = x
    if s == nil:
        return
    match kind:
        case "axis":
            if s.axes[e[2]] != e[3]:
                s.axes[e[2]] = e[3]
                s.pad_change(kind, e[2], e[3])
                call("joystickaxis", [s, e[2] + 1, pad_value(e[3])])
        case "button":
            if s.down[e[2]] != (e[3] != 0):
                s.down[e[2]] = e[3] != 0
                s.pad_change(kind, e[2], e[3])
                call("joystickpressed" if e[3] != 0 else "joystickreleased", [s, e[2] + 1])
        case "hat":
            if s.hats[e[2]] != e[3]:
                s.hats[e[2]] = e[3]
                s.pad_change(kind, e[2], e[3])
                call("joystickhat", [s, e[2] + 1, HATS[e[3]] ?? ""])
        case "removed":
            s.id = nil
            sticks = [x for x in sticks if x != s]
            call("joystickremoved", [s])
func j_poll():
    if real:
        for e in _joy.poll():
            j_deliver(e)

func j_map_of(guid):
    if guid in mappings:
        return mappings[guid]
    for s in all_sticks:
        if s.facts[1] == guid and s.facts[8] != "":
            return s.facts[8]
    return nil
func j_add(map):
    let p = map.split(",")
    if len(p) < 3 or len(p[0]) != 32:
        return false
    mappings[p[0]] = map
    pads_seen[p[0]] = true
    for s in sticks:
        if s.facts[1] == p[0]:
            s.remap()
    return true
func j_string(guid = nil):
    need_type(guid, "string", 1, "getGamepadMappingString")
    let m = j_map_of(guid)
    if m == nil:
        return nil
    if not m.ends_with(","):
        m = m .. ","
    return m if m.contains("platform:") else m .. "platform:" .. PLATFORM .. ","
func j_set(guid = nil, input = nil, kind = nil, index = nil, hat = nil):
    need_type(guid, "string", 1, "setGamepadMapping")
    need_type(input, "string", 2, "setGamepadMapping")
    if input not in PAD_ALL:
        fail(f"Invalid gamepad axis/button: {input}")
    need_type(kind, "string", 3, "setGamepadMapping")
    if kind not in ["axis", "button", "hat"]:
        fail(f"Invalid joystick input type: {kind}")
    need_number(index, 4, "setGamepadMapping")
    if kind == "hat":
        need_type(hat, "string", 5, "setGamepadMapping")
        if hat not in HAT_BITS:
            fail(f"Invalid joystick hat: {hat}")
    if len(guid) != 32:
        fail(f"Invalid joystick GUID: {guid}")
    let k = to_int(index) - 1
    if k < 0:
        fail("Invalid joystick input value.")
    let from_ = f"a{k}" if kind == "axis" else f"b{k}" if kind == "button" else f"h{k}.{HAT_BITS[hat]}"
    let to = SDL_NAME[input] ?? input
    let m = j_map_of(guid)
    if m == nil:
        let name = "Controller"
        for s in all_sticks:
            if s.facts[1] == guid:
                name = s.facts[0]
        m = guid .. "," .. name .. ","
    let parts = m.split(",")
    let out = parts.slice(0, 2)
    let placed = false
    for p in parts.slice(2):
        if p == "" or p.ends_with(":" .. from_) and not p.starts_with(to .. ":"):
            continue
        if p.starts_with(to .. ":"):
            p = to .. ":" .. from_
            placed = true
        elif p.starts_with("platform:") and not placed:
            out.append(to .. ":" .. from_)
            placed = true
        out.append(p)
    if not placed:
        out.append(to .. ":" .. from_)
    return j_add(out.join(",") .. ",")
func j_load(text = nil):
    need_type(text, "string", 1, "loadGamepadMappings")
    if text != "" and not text.contains("\n") and files.has(text):
        text = _ldata.text(files.bytes(text))
    let ok = false
    for line in text.replace("\r", "").split("\n"):
        if line == "" or line[0] == 35:
            continue
        let keep = []
        let mine = true
        for p in line.split(","):
            if p.starts_with("platform:"):
                mine = p.slice(9) == PLATFORM
            else:
                keep.append(p)
        if not mine:
            ok = true
        elif j_add(keep.join(",")):
            ok = true
    if not ok and text != "":
        fail("Invalid gamepad mappings.")
func j_save(name = nil):
    let out = ""
    let ids = [k for k, v in pads_seen]
    ids.sort()
    for guid in ids:
        let m = j_string(guid)
        if m != nil:
            out = out .. m .. ("" if m.ends_with(",") else ",") .. "\n"
    if name != nil:
        filesystem.write(name, out)
    return out
export const joystick = {getJoysticks: () => listed(sticks.copy()), getJoystickCount: () => len(sticks), setGamepadMapping: j_set, loadGamepadMappings: j_load, saveGamepadMappings: j_save, getGamepadMappingString: j_string}
