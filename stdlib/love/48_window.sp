# ---- love.system, love.keyboard, love.mouse, love.window, love.touch ------------------------------------------------------------------------

func s_openURL(u = nil):
    need_name(u, 1, "openURL")
    return false
func s_vibrate(t = 0.5):
    need_number(t ?? 0.5, 1, "vibrate")
export const system = {
    getOS: () => "Windows" if sysm.platform == "windows" else "OS X" if sysm.platform == "macos" else "Android" if sysm.platform == "android" else "Linux", getProcessorCount: () => _love.cpus(),
    getClipboardText: () => win.get_clipboard() if win != nil else "", setClipboardText: (s = nil) => set_clip(need_name(s, 1, "setClipboardText")),
    openURL: s_openURL, getPowerInfo: () => _love.power(), vibrate: s_vibrate, hasBackgroundMusic: () => false}
func set_clip(s):
    if win != nil:
        win.set_clipboard(s)

const KEY_NAMES = "unknown return escape backspace tab space ! \" # % $ & ' ( ) * + , - . / 0 1 2 3 4 5 6 7 8 9 : ; < = > ? @ [ \\ ] ^ _ ` a b c d e f g h i j k l m n o p q r s t u v w x y z capslock f1 f2 f3 f4 f5 f6 f7 f8 f9 f10 f11 f12 printscreen scrolllock pause insert home pageup delete end pagedown right left down up numlock kp/ kp* kp- kp+ kpenter kp0 kp1 kp2 kp3 kp4 kp5 kp6 kp7 kp8 kp9 kp. kp, kp= application power f13 f14 f15 f16 f17 f18 f19 f20 f21 f22 f23 f24 execute help menu select stop again undo cut copy paste find mute volumeup volumedown alterase sysreq cancel clear prior return2 separator out oper clearagain thsousandsseparator decimalseparator currencyunit currencysubunit lctrl lshift lalt lgui rctrl rshift ralt rgui mode audionext audioprev audiostop audioplay audiomute mediaselect www mail calculator computer appsearch apphome appback appforward appstop apprefresh appbookmarks brightnessdown brightnessup displayswitch kbdillumtoggle kbdillumdown kbdillumup eject sleep".split(" ")
const SCAN_NAMES = "unknown a b c d e f g h i j k l m n o p q r s t u v w x y z 1 2 3 4 5 6 7 8 9 0 return escape backspace tab space - = [ ] \\ nonus# ; ' ` , . / capslock f1 f2 f3 f4 f5 f6 f7 f8 f9 f10 f11 f12 printscreen scrolllock pause insert home pageup delete end pagedown right left down up numlock kp/ kp* kp- kp+ kpenter kp1 kp2 kp3 kp4 kp5 kp6 kp7 kp8 kp9 kp0 kp. nonusbackslash application power kp= f13 f14 f15 f16 f17 f18 f19 f20 f21 f22 f23 f24 execute help menu select stop again undo cut copy paste find mute volumeup volumedown kp, kp=400 international1 international2 international3 international4 international5 international6 international7 international8 international9 lang1 lang2 lang3 lang4 lang5 lang6 lang7 lang8 lang9 alterase sysreq cancel clear prior return2 separator out oper clearagain crsel exsel kp00 kp000 thsousandsseparator decimalseparator currencyunit currencysubunit kp( kp) kp{ kp} kptab kpbackspace kpa kpb kpc kpd kpe kpf kpxor kpower kp% kp< kp> kp& kp&& kp| kp|| kp: kp# kp@ kp! kpmemstore kpmemrecall kpmemclear kpmem+ kpmem- kpmem* kpmem/ kp+- kpclear kpclearentry kpbinary kpoctal kpdecimal kphex lctrl lshift lalt lgui rctrl rshift ralt rgui mode audionext audioprev audiostop audioplay audiomute mediaselect www mail calculator computer acsearch achome acback acforward acstop acrefresh acbookmarks brightnessdown brightnessup displayswitch kbdillumtoggle kbdillumdown kbdillumup eject sleep app1 app2".split(" ")
# by the number Linux gives a key; Windows has the same ones for all but the keys with a prefix
const SCAN_AT = "- escape 1 2 3 4 5 6 7 8 9 0 - = backspace tab q w e r t y u i o p [ ] return lctrl a s d f g h j k l ; ' ` lshift \\ z x c v b n m , . / rshift kp* lalt space capslock f1 f2 f3 f4 f5 f6 f7 f8 f9 f10 numlock scrolllock kp7 kp8 kp9 kp- kp4 kp5 kp6 kp+ kp1 kp2 kp3 kp0 kp. - lang5 nonusbackslash f11 f12 international1 lang3 lang4 international4 international2 international5 kp, kpenter rctrl kp/ printscreen ralt - home up pageup left right end down pagedown insert delete - mute volumedown volumeup power kp= kp+- pause - kp, lang1 lang2 international3 lgui rgui application stop again - undo - copy - paste find cut help menu calculator - sleep".split(" ")
const SCAN_FAR = {28: 96, 29: 97, 53: 98, 55: 99, 56: 100, 71: 102, 72: 103, 73: 104, 75: 105, 77: 106, 79: 107, 80: 108, 81: 109, 82: 110, 83: 111, 91: 125, 92: 126, 93: 127, 69: 69}
const KEY_OF_SCAN = {"nonus#": "#", "nonusbackslash": "<", "acsearch": "appsearch", "achome": "apphome", "acback": "appback", "acforward": "appforward", "acstop": "appstop", "acrefresh": "apprefresh", "acbookmarks": "appbookmarks"}
let key_set = nil
let scan_set = nil
func key_known(k):
    if key_set == nil:
        key_set = {n: true for n in KEY_NAMES}
    return k in key_set
func scan_known(k):
    if scan_set == nil:
        scan_set = {n: true for n in SCAN_NAMES}
        scan_set["kp "] = true
    return k in scan_set
func key_named(k):
    return "application" if k == "menu" else k if key_known(k) else "unknown"
func scan_at(code):
    let name = SCAN_AT[code] if code >= 0 and code < len(SCAN_AT) else "-"
    return "unknown" if name == "-" and code != 12 else name
func scancode_of(ev, k):
    let s = ev["scancode"]
    if s != nil:
        return s
    let c = ev["code"]
    if c == nil:
        return k
    if sysm.platform == "windows":
        return scan_at(SCAN_FAR[c & 255] ?? 0 if c & 256 != 0 else c)
    return scan_at(c - 8)
# the number of a scancode in this window's events, or nil
func code_of(sc):
    for i, n in SCAN_AT:
        if n == sc and (n != "-" or i == 12):
            if sysm.platform != "windows":
                return i + 8
            for k, v in SCAN_FAR:
                if v == i:
                    return k | 256
            return i
    return nil
# (no `...`: an array for every call would cost more than all the rest)
func k_isDown(a = nil, b = nil, c = nil, d = nil, e = nil, f = nil, g = nil, h = nil, i = nil, j = nil, k = nil, l = nil, m = nil, n = nil, o = nil, p = nil):
    if c == nil and key_set != nil and a in key_set and (b == nil or b in key_set):
        return a in keys or b != nil and b in keys
    return keys_down([a, b, c, d, e, f, g, h, i, j, k, l, m, n, o], p)
func keys_down(k, more):
    if more != nil:
        fail("too many arguments to 'isDown': give it a table of keys")
    while len(k) > 0 and k[len(k) - 1] == nil:
        k.pop()
    let down = false
    for i, name in flat(k):
        if not key_known(need_name(name, i + 1, "isDown")):
            fail(f"Invalid key constant: {name}")
        down = down or name in keys
    return down
func k_isScanDown(...k):
    if len(k) == 0:
        fail("bad argument #1 to 'isScancodeDown' (string expected, got no value)")
    let down = false
    for i, name in flat(k):
        if not scan_known(need_name(name, i + 1, "isScancodeDown")):
            fail(f"Invalid scancode: {name}")
        down = down or name in scans
    return down
func k_fromScan(sc = nil):
    if not scan_known(need_name(sc, 1, "getKeyFromScancode")):
        fail(f"Invalid scancode: {sc}")
    let c = code_of(sc) if real else nil
    let k = win.ctl("key", c) if c != nil else nil
    if k != nil and key_named(k) != "unknown":
        return key_named(k)
    return KEY_OF_SCAN[sc] ?? (sc if key_known(sc) and sc != "mode" else "unknown")
func k_toScan(k = nil):
    if not key_known(need_name(k, 1, "getScancodeFromKey")):
        fail(f"Invalid key constant: {k}")
    if real:
        for i in range(1, len(SCAN_AT)):
            let sc = scan_at(i)
            if sc != "unknown" and k != "unknown" and k_fromScan(sc) == k:
                return sc
    for sc, name in KEY_OF_SCAN:
        if name == k and k != "<" and k != "#":
            return sc
    return k if scan_known(k) and k != "mode" else "unknown"
func set_repeat(on = nil):
    need_bool(on, 1, "setKeyRepeat")
    key_repeat = on
func set_text_input(on = nil, ...a):
    need_bool(on, 1, "setTextInput")
    if len(a) > 0:
        need_numbers(a + [nil for i in range(4 - len(a))], 2, "setTextInput")
    text_input = on
export const keyboard = {isDown: k_isDown, isScancodeDown: k_isScanDown, setKeyRepeat: set_repeat, hasKeyRepeat: () => key_repeat, setTextInput: set_text_input, hasTextInput: () => text_input,
    getKeyFromScancode: k_fromScan, getScancodeFromKey: k_toScan, hasScreenKeyboard: () => false}

# ---- the mouse
func m_isDown(...b):
    if len(b) == 1 and type(b[0]) == "int":
        return b[0] in buttons
    let down = false
    for i, n in flat(b):
        need_number(n, i + 1, "isDown")
        down = down or to_int(n) in buttons
    return down
func m_setPosition(x = nil, y = nil):
    need_numbers([x, y], 1, "setPosition")
    m_go(x, y)
func m_go(x, y):
    mouse_x = to_int(x)
    mouse_y = to_int(y)
    if real:
        win.ctl("warp", mouse_x, mouse_y)
func m_setX(x = nil):
    need_number(x, 1, "setX")
    m_go(x, mouse_y)
func m_setY(y = nil):
    need_number(y, 1, "setY")
    m_go(mouse_x, y)
func m_setVisible(on = nil):
    need_bool(on, 1, "setVisible")
    mouse_visible = on
    show_cursor()
const CURSORS = {"arrow": "arrow", "ibeam": "ibeam", "wait": "wait", "crosshair": "crosshair", "waitarrow": "wait", "sizenwse": "move", "sizenesw": "move", "sizewe": "resize_h", "sizens": "resize_v",
    "sizeall": "move", "no": "no", "hand": "hand"}
export class Cursor extends Base:
    let shape = "arrow"
    let px = nil
    let hot = [0, 0]
    func init(self, shape, px = nil, hot = nil):
        self.shape = shape
        self.px = px
        self.hot = hot ?? [0, 0]
    func getType(self):
        return self.shape
    override func kinds(self):
        return ["Cursor", "Object"]
let pictured = false
func show_cursor():
    if win == nil:
        return
    let picture = cursor != nil and cursor.px != nil and mouse_visible
    if pictured and not picture:
        win.ctl("image")
    pictured = picture
    if picture:
        win.ctl("image", cursor.px, cursor.hot[0], cursor.hot[1])
    else:
        win.set_cursor("none" if not mouse_visible else "arrow" if cursor == nil else CURSORS[cursor.shape] ?? "arrow")
func m_newCursor(what = nil, x = 0, y = 0):
    let d = what if is_instance(what, ImageData) else image_data(what) if type(what) == "string" or is_instance(what, File) or is_instance(what, FileData) else nil
    if d == nil:
        fail(f"bad argument #1 to 'newCursor' (ImageData expected, got {got(what)})")
    x = to_int(x ?? 0)
    y = to_int(y ?? 0)
    if d.fmt != "rgba8":
        fail("Cannot create cursor: Cursor images must have the rgba8 pixel format")
    if x < 0 or y < 0 or x >= d.getWidth() or y >= d.getHeight():
        fail("Cannot create cursor: Cursor hot spot doesn't lie within cursor")
    return Cursor("image", d.clone().px, [x, y])
let system_cursors = {}
func m_systemCursor(name = nil):
    if need_name(name, 1, "getSystemCursor") not in CURSORS:
        fail(f"Invalid system cursor type: {name}")
    system_cursors[name] ??= Cursor(name)
    return system_cursors[name]
func m_setCursor(c = nil):
    if c != nil and not is_instance(c, Cursor):
        fail(f"bad argument #1 to 'setCursor' (Cursor expected, got {got(c)})")
    cursor = c
    show_cursor()
func set_grabbed(on = nil):
    need_bool(on, 1, "setGrabbed")
    mouse_grabbed = on
    if real:
        win.ctl("grab", on)
func set_relative(on = nil):
    need_bool(on, 1, "setRelativeMode")
    mouse_relative = on
    if real:
        win.ctl("relative", on)
    return true
export const mouse = {
    getPosition: () => [mouse_x, mouse_y], getX: () => mouse_x, getY: () => mouse_y, isDown: m_isDown, setPosition: m_setPosition, setX: m_setX, setY: m_setY,
    setVisible: m_setVisible, isVisible: () => mouse_visible, setGrabbed: set_grabbed, isGrabbed: () => mouse_grabbed, setRelativeMode: set_relative, getRelativeMode: () => mouse_relative,
    newCursor: m_newCursor, getSystemCursor: m_systemCursor, setCursor: m_setCursor, getCursor: () => cursor, isCursorSupported: () => true}

# ---- the window
const FLAGS = {fullscreen: false, fullscreentype: "desktop", vsync: 1, msaa: 0, stencil: true, depth: 0, resizable: false, minwidth: 1, minheight: 1, borderless: false, centered: true, display: 1,
    highdpi: false, usedpiscale: true, refreshrate: 0, x: 0, y: 0}
const FULL = ["exclusive", "desktop"]
let place = [0, 0]             # where the window is, as far as the program knows
let before = nil               # its size before it filled the screen
let screen_on = false
# the screens: [[name, x, y, w, h, [[w, h], ...]], ...]
func displays():
    return (win.ctl("screen") if win != nil else nil) ?? [["screen", 0, 0, 1920, 1080, [[1920, 1080], [1280, 720], [800, 600]]]]
func display_at(i, fn):
    if i == nil:
        return displays()[0]
    need_number(i, 1, fn)
    let l = displays()
    return l[to_int(i) - 1] if i >= 1 and i <= len(l) else nil
func new_screen(w, h):
    screen = gfx.canvas(w, h)
    if gpu > 0:
        _gl.samples(screen, flags["msaa"] ?? 0)
    if len(rts) == 0:
        retarget()
func read_flags(f, base):
    let out = {k: v for k, v in base}
    if f == nil:
        return out
    if type(f) != "table":
        fail(f"bad argument #3 to 'setMode' (table expected, got {got(f)})")
    for k, v in f:
        if type(k) != "string" or k not in FLAGS:
            fail(f"Invalid window setting: {k}")
        if v == nil:
            continue
        if k == "fullscreentype":
            out[k] = one_of("fullscreen type", need_name(v, -1, "setMode"), FULL)
        elif k == "vsync":
            out[k] = (1 if v else 0) if type(v) == "bool" else to_int(v) if type(v) in ["int", "float"] else out[k]
        elif type(FLAGS[k]) == "bool":
            out[k] = v != false
        else:
            out[k] = to_int(v) if type(v) in ["int", "float"] else out[k]
    if f["x"] != nil or f["y"] != nil:
        out["placed"] = true
    return out
# let the graphics card draw, if there is OpenGL (the environment variable SPRINT_GPU=0 says no); otherwise the program does it itself
func use_gpu():
    if real:
        win.wait_ms = 0          # the frame loop does the waiting
    gpu_waits = false
    gpu = win.ctl("gl", flags["vsync"] ?? 1) ?? 0 if real and win != nil else 0
    if gpu > 0 and not gpu_wanted and (flags["msaa"] ?? 0) < 2:
        let name = _gl.gpu()[2].lower()
        if len(_gl.gpu()) < 4 and len([k for k in ["llvmpipe", "softpipe", "swrast", "swiftshader", "software", "basic render"] if k in name]) > 0:
            win.ctl("nogl")
            gpu = 0
            gpu_waits = true
# something that is slow without OpenGL is about to be used
func want_gpu():
    gpu_wanted = true
    if gpu_waits:
        use_gpu()
        if gpu > 0:
            _gl.samples(screen, flags["msaa"] ?? 0)
            retarget()
func no_gpu():
    if gpu > 0:
        gpu = 0
        retarget()
# gives the window the size and the rest that `flags` says
func set_window(w, h, f):
    if len(rts) > 0 or rts_ds != nil:
        fail("love.window.setMode cannot be called while a Canvas is active in love.graphics.")
    f.minwidth = max2(f.minwidth, 1)
    f.minheight = max2(f.minheight, 1)
    let all = displays()
    f.display = clamped(f.display, 1, len(all))
    let d = all[f.display - 1]
    if w == 0 or h == 0 or f.fullscreen:
        before = [w, h] if w != 0 and h != 0 else before
        w = d[3]
        h = d[4]
    let was = flags["fullscreen"] ?? false
    flags = f
    let first = win == nil
    if first:
        win = winlib.open(w, h, caption, "native" if real else "headless")
        win.set_raw(true)
        use_gpu()
    if was and not f.fullscreen:
        win.ctl("full", false)
    if not f.fullscreen:
        win.resize(w, h)
    else:
        win.width = w
        win.height = h
        win.ctl("fit", w, h)
    apply_flags(true, d, w, h)
    new_screen(w, h)
    mat = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0]
    scissor = nil
    retarget()
    return true
func apply_flags(move, d = nil, w = 0, h = 0):
    if win == nil:
        return
    let f = flags
    for k, v in FLAGS:
        f[k] ??= v
    win.ctl("border", not f.borderless)
    win.ctl("limits", f.resizable, f.minwidth, f.minheight)
    if f.fullscreen:
        win.ctl("full", true)
        place = [0, 0]
    elif move or f["placed"]:
        d ??= displays()[clamped(f.display, 1, len(displays())) - 1]
        if f["placed"]:
            place = [f.x, f.y]
        elif f.centered:
            place = [(d[3] - w) // 2, (d[4] - h) // 2]
        win.ctl("move", d[1] + place[0], d[2] + place[1])
    if icon != nil:
        win.ctl("icon", icon.px)
func w_setMode(w = nil, h = nil, f = nil):
    need_numbers([w, h], 1, "setMode")
    return set_window(to_int(w), to_int(h), read_flags(f, FLAGS))
func w_updateMode(...a):
    if len(a) == 0:
        fail("Expected at least one argument")
    let w = screen.width()
    let h = screen.height()
    let f = a[0]
    if type(f) == "int" or type(f) == "float":
        need_number(a[1] if len(a) > 1 else nil, 2, "updateMode")
        w = to_int(f)
        h = to_int(a[1])
        f = a[2] if len(a) > 2 else nil
    return set_window(w, h, read_flags(f, w_flags()))
func w_getMode(into = nil):
    let out = into if type(into) == "table" else {}
    for k, v in w_flags():
        if k != "placed":
            out[k] = v
    return [screen.width(), screen.height(), out]
func w_flags():
    let out = {}
    for k, v in FLAGS:
        out[k] = flags[k] ?? v
    let at = where()
    out.x = at[0]
    out.y = at[1]
    return out
func where():
    return (win.ctl("pos") if real and win != nil else nil) ?? place
func w_setFullscreen(on = nil, how = nil):
    need_bool(on, 1, "setFullscreen")
    if how != nil:
        one_of("fullscreen type", need_name(how, 2, "setFullscreen"), FULL)
    if win == nil:
        return false
    if len(rts) > 0 or rts_ds != nil:
        fail("love.window.setFullscreen cannot be called while a Canvas is active in love.graphics.")
    apply_flags(false)
    flags.fullscreentype = how ?? flags.fullscreentype
    if on == flags.fullscreen:
        return true
    if on:
        before = [screen.width(), screen.height()]
    flags.fullscreen = on
    win.ctl("full", on)
    let d = displays()[0]
    let [w, h] = [d[3], d[4]] if on else before ?? [800, 600]
    if on:
        win.ctl("fit", w, h)
        win.width = w
        win.height = h
    else:
        win.resize(w, h)
    if w != screen.width() or h != screen.height():
        new_screen(w, h)
        queue.append(["resize", w, h])
    return true
func w_title(s = nil):
    caption = need_name(s, 1, "setTitle")
    if win != nil:
        win.set_title(caption)
func w_modes(i = nil):
    let d = display_at(i, "getFullscreenModes")
    return listed([{width: m[0], height: m[1]} for m in d[5]] if d != nil else [])
func w_desktop(i = nil):
    let d = display_at(i, "getDesktopDimensions")
    return [d[3], d[4]] if d != nil else [0, 0]
func w_displayName(i = nil):
    need_number(i, 1, "getDisplayName")
    let d = display_at(i, "getDisplayName")
    if d == nil:
        fail(f"Invalid display index: {to_int(i)}")
    return d[0]
func w_setIcon(d = nil):
    if not is_instance(d, ImageData):
        fail(f"bad argument #1 to 'setIcon' (ImageData expected, got {got(d)})")
    if d.fmt != "rgba8":
        fail("setIcon only accepts 32-bit RGBA images.")
    icon = d
    if win != nil:
        win.ctl("icon", d.px)
    return true
func w_setPosition(x = nil, y = nil, d = nil):
    need_numbers([x, y], 1, "setPosition")
    let all = displays()
    let s = all[clamped(to_int(d ?? 1), 1, len(all)) - 1]
    place = [to_int(x), to_int(y)]
    if win != nil:
        win.ctl("move", s[1] + place[0], s[2] + place[1])
func w_getPosition():
    let p = where()
    for i, d in displays():
        if p[0] >= d[1] and p[1] >= d[2] and p[0] < d[1] + d[3] and p[1] < d[2] + d[4]:
            return [p[0] - d[1], p[1] - d[2], i + 1]
    return [p[0], p[1], 1]
func w_setVSync(v = nil):
    need_number(v, 1, "setVSync")
    flags.vsync = to_int(v)
    if gpu > 0:
        use_gpu()
func w_sleep(on = nil):
    need_bool(on, 1, "setDisplaySleepEnabled")
    screen_on = on
    if win != nil:
        win.ctl("sleep", on)
func w_pixels(fn, a):
    need_number(a[0] if len(a) > 0 else nil, 1, fn)
    if len(a) > 1:
        need_number(a[1], 2, fn)
    return a[:min2(len(a), 2)]
func w_state(bit):
    return win != nil and (win.ctl("state") ?? 0) & bit != 0
func w_do(what):
    if win != nil:
        win.ctl(what)
func w_box(title = nil, text = nil, ...a):
    title = need_name(title, 1, "showMessageBox")
    text = need_name(text, 2, "showMessageBox")
    let names = nil
    let kind = a[0] if len(a) > 0 else nil
    if kind != nil and type(kind) in ["table", "array"]:
        names = _love.list(kind)
        if len(names) == 0:
            fail("Must have at least one messagebox button.")
        kind = a[1] if len(a) > 1 else nil
    if kind != nil:
        one_of("messagebox type", need_name(kind, 3, "showMessageBox"), ["error", "warning", "info"])
    if not real:
        print(title .. ": " .. text)
        return 1 if names != nil else true
    let picked = ask(title, text, names ?? ["OK"])
    return picked if names != nil else true
# a box over the frame; the event loop is stopped until a button is pressed
func ask(title, text, names):
    let w = screen.width()
    let h = screen.height()
    let c = gfx.canvas(w, h)
    c.blit(screen, 0, 0)
    c.set_alpha(110)
    c.fill_rect(0, 0, w, h, 0)
    c.set_alpha(255)
    let bw = min2(w - 20, 420)
    let lines = [title, ""] + listed_lines(text, bw - 40)
    let bh = min2(h - 20, 90 + len(lines) * 18)
    let x = (w - bw) // 2
    let y = (h - bh) // 2
    let bx = (bw - 40) // len(names)
    let at = 1
    while true:
        c.fill_rect(x, y, bw, bh, 0xF2F2F2)
        c.fill_rect(x, y, bw, 4, 0x3A7BD5)
        for i, l in lines:
            if y + 20 + i * 18 < y + bh - 60:
                c.text(x + 20, y + 18 + i * 18, l, 0x202020)
        for i, n in names:
            c.fill_rect(x + 20 + i * bx, y + bh - 44, bx - 8, 28, 0x3A7BD5 if i + 1 == at else 0xC8D4E4)
            c.text(x + 32 + i * bx, y + bh - 38, to_string(n), 0xFFFFFF if i + 1 == at else 0x202020)
        win.present(c)
        win.set_wait(50)
        for ev in win.poll():
            match ev["type"]:
                case "quit":
                    return len(names)
                case "key_down":
                    match ev["key"]:
                        case "return" | "space" | "kpenter":
                            return at
                        case "escape":
                            return len(names)
                        case "left":
                            at = max2(at - 1, 1)
                        case "right" | "tab":
                            at = at % len(names) + 1
                        case _:
                            pass
                case "mouse_down":
                    if ev["y"] >= y + bh - 44 and ev["y"] < y + bh - 16 and ev["x"] >= x + 20 and ev["x"] < x + 20 + bx * len(names):
                        return (ev["x"] - x - 20) // bx + 1
                case _:
                    pass
func last_space(s, n):
    let i = n - 1
    while i > 0 and s[i] != 32:
        i -= 1
    return i
func listed_lines(text, w):
    let out = []
    for l in text.split("\n"):
        while len(l) > 0:
            let n = min2(len(l), max2(w // 8, 8))
            if n < len(l):
                let k = last_space(l, n)
                n = k + 1 if k > 0 else n
            out.append(l.slice(0, n))
            l = l.slice(n, len(l))
    return out
export const window = {
    setMode: w_setMode, updateMode: w_updateMode, getMode: w_getMode, setTitle: w_title, getTitle: () => caption,
    setFullscreen: w_setFullscreen, getFullscreen: () => [flags["fullscreen"] ?? false, flags["fullscreentype"] ?? "desktop"], getFullscreenModes: w_modes,
    getDesktopDimensions: w_desktop, getDisplayCount: () => len(displays()), getDisplayName: w_displayName, getDisplayOrientation: (i = nil) => "unknown", isOpen: () => win != nil, close: () => close_now(),
    hasFocus: () => focused, hasMouseFocus: () => hovered, isVisible: () => seen and win != nil, isMinimized: () => w_state(1), isMaximized: () => w_state(2), minimize: () => w_do("mini"),
    maximize: () => w_do("maxi"), restore: () => w_do("restore"), requestAttention: (on = false) => w_do("flash"), setIcon: w_setIcon, getIcon: () => icon, setPosition: w_setPosition, getPosition: w_getPosition,
    setVSync: w_setVSync, getVSync: () => flags["vsync"] ?? 1, getDPIScale: () => 1.0, getNativeDPIScale: () => 1.0, getSafeArea: () => [0, 0, screen.width(), screen.height()],
    toPixels: (...a) => w_pixels("toPixels", a), fromPixels: (...a) => w_pixels("fromPixels", a),
    setDisplaySleepEnabled: w_sleep, isDisplaySleepEnabled: () => screen_on, showMessageBox: w_box}
func close_now():
    if win != nil:
        win.close()
        win = nil
        no_gpu()

# ---- touches: a window has none of its own; headless runs may send {type: "touch", what: "pressed" | "moved" | "released", id, x, y, pressure}
func touch_event(ev):
    let id = ev["id"]
    let old = fingers[id] ?? [ev["x"], ev["y"], 1.0]
    let p = [ev["x"] ?? old[0], ev["y"] ?? old[1], ev["pressure"] ?? 1.0]
    if ev["what"] == "released":
        delete(fingers, id)
    else:
        fingers[id] = p
    call("touch" .. ev["what"], [id, p[0], p[1], p[0] - old[0], p[1] - old[1], p[2]])
func finger(id, fn):
    if id == nil or id not in fingers:
        fail(f"bad argument #1 to '{fn}' (touch id expected, got {got(id)})")
    return fingers[id]
export const touch = {getTouches: () => listed(table.keys(fingers)), getPosition: (id = nil) => finger(id, "getPosition")[:2], getPressure: (id = nil) => finger(id, "getPressure")[2]}

