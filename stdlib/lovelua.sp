# lovelua: plays LÖVE games written in Lua: a directory with main.lua (and conf.lua), or a .love file.
#
#   sprint love mygame/                       # what a player types
#   import lovelua
#   lovelua.play("mygame", {save: "saves"})   # sprint run --allow-window --allow-read=mygame --allow-write=saves play.sp
#
# The Lua code is translated by the lua module and draws, sounds and reads its input through the love module; what LÖVE itself writes in Lua (love.run,
# love.handlers, the error screen, ...) is in loveboot. The ffi, sockets and other C modules are missing: require says so.
import fs
import io
import love
import loveboot
import lua
import sys
import table

let G = lua.G
export let api = love.callbacks          # Lua's global `love` is the very table the callbacks are looked up in
let events = ["load", "update", "draw", "keypressed", "keyreleased", "textinput", "textedited", "mousepressed", "mousereleased", "mousemoved",
    "wheelmoved", "focus", "mousefocus", "visible", "resize", "filedropped", "directorydropped", "lowmemory", "touchpressed", "touchreleased",
    "touchmoved", "gamepadpressed", "gamepadreleased", "gamepadaxis", "joystickaxis", "joystickhat", "displayrotated", "threaderror", "joystickpressed", "joystickreleased", "joystickadded", "joystickremoved"]
let modules = {}                  # the love modules as they are before the game changes them
let waiting = []                  # events a game with its own love.run has not asked for yet
let last_error = ""

func read_source(path):
    let i = love.filesystem.getInfo(path)
    return love.text(love.files.bytes(path)) if i != nil and i["type"] == "file" else nil
func load_chunk(name, mode = nil):
    let s = read_source(name)
    if s == nil:
        return [nil, f"Could not open file {name}. Does not exist."]
    let r = G["load"](s, f"@{name}")
    if type(r) == "array":
        throw error("LoveError", "Syntax error: " .. r[1] .. "\n")
    return r
func handler(name):
    func pass_on(...a):
        let f = api[name]
        return f(...a) if f != nil else nil
    return pass_on
func next_event():
    if len(waiting) == 0:
        waiting.extend(love.event.poll())
    return waiting.remove_at(0) if len(waiting) > 0 else nil
func set_paths(p):
    G["package"]["path"] = p
const COMPATIBLE = ["11.5", "11.0", "11.1", "11.2", "11.3", "11.4"]
const LOOP_PARTS = {"event": ["pump", "poll"], "timer": ["step", "sleep"], "graphics": ["isActive", "origin", "clear", "getBackgroundColor", "present"]}
let first = {}                    # these functions as they are before the game starts
# many games load the ffi for a library that is only there on some systems: they get as far as they would without that library
const NO_FFI = """
local function none() error("the C functions of the ffi are not there in Sprint", 3) end
local out = setmetatable({}, {__index = none, __newindex = none})
return {os = love.system.getOS() == "OS X" and "OSX" or love.system.getOS(), arch = jit and jit.arch or "x64", C = out, cdef = function() end, metatype = function() end,
    load = function(name) error(tostring(name) .. ": cannot open shared object file: No such file or directory", 2) end,
    abi = function(what) return what == "64bit" or what == "le" or what == "fpu" end, errno = function() return 0 end,
    new = none, cast = none, typeof = none, string = none, copy = none, fill = none, sizeof = none, istype = function() return false end, gc = none, offsetof = none}
"""
let usual = []                    # LÖVE's own love.run and love.errorhandler
func compatible(a = nil, b = nil, c = nil):
    if type(a) == "string":
        let v = a if a.count(".") >= 2 else a .. ".0"
        return v in [x .. ".0" for x in COMPATIBLE]
    for i, x in [a, b]:
        if type(x) not in ["int", "float"]:
            throw error("LuaError", f"bad argument #{i + 1} to 'isVersionCompatible' (number expected, got {lua.type_name(x)})")
    return b >= 0 and b <= 5 and a == 11 and (c ?? 0) == 0

func setup():
    love.set_lua(true)
    lua.set_reader(read_source)
    for name, part in {"graphics": love.graphics, "audio": love.audio, "sound": love.sound, "system": love.system, "keyboard": love.keyboard,
        "mouse": love.mouse, "window": love.window, "timer": love.timer, "math": love.math, "image": love.image, "filesystem": love.filesystem,
        "event": love.event, "data": love.data, "joystick": love.joystick, "font": love.font, "touch": love.touch, "physics": love.physics, "thread": love.thread, "video": love.video}:
        let t = {}
        for k, v in part:
            t[k] = v
        api[name] = t
        modules[name] = part
    api["filesystem"]["load"] = load_chunk
    api["filesystem"]["setRequirePath"] = set_paths
    api["filesystem"]["getRequirePath"] = func(): G["package"]["path"]
    api["event"]["poll"] = func(): next_event
    api["event"]["wait"] = next_event
    api["event"]["poll_i"] = next_event
    api["_modules"] = {}
    api["_version"] = "11.5"
    api["_version_major"] = 11
    api["_version_minor"] = 5
    api["_version_revision"] = 0
    api["_os"] = love.system.getOS()
    api["getVersion"] = func(): [11, 5, 0, "Mysterious Mysteries"]
    api["_version_codename"] = "Mysterious Mysteries"
    api["_version_compat"] = {}
    for i, v in COMPATIBLE:
        api["_version_compat"][i + 1] = v
    api["isVersionCompatible"] = compatible
    api["hasDeprecationOutput"] = func(): love.warnings()
    api["setDeprecationOutput"] = func(on = nil): love.warnings(on)
    G["love"] = api
    G["package"]["preload"]["ffi"] = lua.compile(NO_FFI, "ffi")
    lua.compile(loveboot.TEXT, "[love \"callbacks.lua\"]")(api)
    api["createhandlers"]()
    usual = [api["run"], api["errorhandler"]]
    for part, names in LOOP_PARTS:
        first[part] = {k: api[part][k] for k in names}
    let known = {k: v for k, v in api["handlers"]}
    func own_handler(name):
        let h = api["handlers"]
        let f = h[name]
        if f == nil:
            if known[name] != nil or name in ["load", "update", "draw"]:
                return nil
            lua.raise(f"[love \"callbacks.lua\"]:52: Unknown event: {name}")
        return f if f != known[name] else nil
    love.set_dispatcher(own_handler)
    G["package"]["loaded"]["love"] = api
    for name in table.keys(api):
        if type(api[name]) == "table" and name not in ["handlers", "_modules", "_version_compat"]:
            G["package"]["loaded"][f"love.{name}"] = api[name]
setup()

# a thread's own Lua state: love has only love.thread and love.filesystem until it asks for more with require("love.timer")
func thread_require(E, name):
    if not name.starts_with("love.") or type(api[name.slice(5, len(name))]) != "table":
        return nil
    let part = name.slice(5, len(name))
    let t = {}
    for k, v in modules[part] ?? api[part]:
        t[k] = v
    E["love"][part] = t
    E["package"]["loaded"][name] = t
    return t
func thread_code(text, name):
    let E = lua.new_state(thread_require)
    E["love"] = {}
    E["package"]["loaded"]["love"] = E["love"]
    for k, v in api:
        if type(k) == "string" and (k.starts_with("_") or k in ["getVersion", "isVersionCompatible", "hasDeprecationOutput", "setDeprecationOutput"]):
            E["love"][k] = v
    thread_require(E, "love.thread")
    thread_require(E, "love.data")
    thread_require(E, "love.filesystem")
    return lua.load_in(E, text, name)
func thread_problem(e):
    return lua.error_text(e) .. "\nstack traceback:" .. trace_of(e)
func trace_of(e):
    let t = e.trace
    return "\n" .. t if type(t) == "string" else ""
love.set_threads(thread_code, thread_problem, lua.set_pass_on)

# what a game may set in conf.lua, with LÖVE's defaults
func configure(dir):
    let modules = {}
    for k in ["audio", "data", "event", "font", "graphics", "image", "joystick", "keyboard", "math", "mouse", "physics", "sound", "system", "thread", "timer",
        "touch", "video", "window"]:
        modules[k] = true
    let c = {"identity": false, "appendidentity": false, "version": "11.5", "console": false, "accelerometerjoystick": true, "externalstorage": false,
        "gammacorrect": false, "audio": {"mic": false, "mixwithsystem": true}, "modules": modules,
        "title": "Untitled", "window": {"width": 800, "height": 600, "borderless": false, "resizable": false, "minwidth": 1, "minheight": 1,
        "fullscreen": false, "fullscreentype": "desktop", "vsync": 1, "msaa": 0, "display": 1, "highdpi": false, "usedpiscale": true, "centered": true}}
    let problem = nil
    if read_source("conf.lua") != nil:
        try:
            G["require"]("conf")
        catch e:
            problem = e
    if problem == nil and api["conf"] != nil:
        try:
            api["conf"](c)
        catch e:
            problem = e
    return [c, problem]
func base_name(path):
    let p = [x for x in path.replace("\\", "/").split("/") if x != "" and x != "."]
    let n = p[^1] if len(p) > 0 else "game"
    return n[:len(n) - 5] if n.ends_with(".love") else n

# Plays the game in the directory (or .love file) `path` until it quits and returns its exit code. options: those of love.run (backend, frames,
# events, on_frame, dt), args: strings for love.load, save: a directory that gets a subdirectory with the game's identity for what it writes
# (without it, files live in memory only)
export func play(path, options = nil):
    let o = {}
    for k, v in options ?? {}:
        o[k] = v
    if not there(path):
        throw error("LoveError", f"No game at {path}")
    love.mount_game(path)
    if read_source("main.lua") == nil:
        throw error("LoveError", f"No code to run: {path} has no main.lua")
    let args = {}
    for i, a in o["args"] ?? []:
        args[i + 2] = a
    args[-2] = "love"
    args[1] = path
    api["arg"]["optionIndices"][1] = true
    G["arg"] = args
    let [c, problem] = configure(path)
    let w = c["window"] if type(c["window"]) == "table" else nil
    let id = c["identity"] if type(c["identity"]) == "string" else base_name(path)
    for name in table.keys(modules):
        if type(c["modules"]) == "table" and not c["modules"][name] and name not in ["filesystem", "data"]:
            delete(api, name)
            delete(G["package"]["loaded"], f"love.{name}")
    if w != nil:
        o["title"] ??= to_string(w["title"] ?? c["title"] ?? "Untitled")
        o["width"] ??= w["width"]
        o["height"] ??= w["height"]
        o["flags"] ??= {k: v for k, v in w if k not in ["title", "width", "height", "icon", "gammacorrect"]}
    o["identity"] = id
    if "save" in o:
        love.files.set_save(f"{o['save']}/{id}", o["save"])
        delete(o, "save")
    if w == nil or type(c["modules"]) == "table" and not c["modules"]["window"]:
        o["windowless"] = true
    love.open(o)
    defer love.close_window()
    let v = to_string(c["version"] ?? "11.5")
    if not compatible(v):
        print(f"This game indicates it was made for version '{v}' of LOVE.\nIt may not be compatible with the running version (11.5).")
    o["before"] = func(): begin(w, problem)
    o["loop"] = own_loop
    if api["errorhandler"] != usual[1] or api["errhand"] != usual[1] or o["backend"] != "headless":
        o["on_error"] = on_error
    elif o["backend"] == "headless":
        o["on_error"] = own_error
    return love.run(nil, o)
func begin(w, problem):
    if problem != nil:
        throw problem
    if w != nil and w["icon"] != nil:
        love.window.setIcon(love.image.newImageData(w["icon"]))
    G["require"]("main")
# the frame loop: the love module's own, unless the game has put another in its place
func own_loop():
    let run = api["run"]
    if run == nil:
        return nil
    # a game that has replaced something that LÖVE's loop calls gets that very loop
    for part, names in LOOP_PARTS:
        for k in names:
            if (api[part] ?? {})[k] != (first[part] ?? {})[k]:
                return api["run"]
    return run if run != usual[0] else nil
func there(path):
    try:
        return fs.exists(path)
    catch e:
        return false
# a game that stopped with an error: its handler, or LÖVE's, gets the message and may go on with a loop of its own
func on_error(e):
    let f = api["errorhandler"] ?? api["errhand"]
    if f == nil:
        throw e
    lua.set_trace(e)
    defer lua.set_trace(nil)
    return f(lua.error_value(e)) ?? 1
# without a window there is nobody to read LÖVE's error screen: the error goes to the caller
func own_error(e):
    if api["errorhandler"] == usual[1] or api["errorhandler"] == nil and api["errhand"] == usual[1]:
        throw e
    return on_error(e)

# the command line: sprint love DIR [ARGS...]; the first argument is the directory for saved files
const AGAIN = 213          # what the command `sprint love` takes as "start the game again" (love.event.quit("restart"))
export func main():
    let a = [x for x in sys.args]
    try:
        let rc = play(a[1], {save: a[0], args: a[2:]} if a[0] != "" else {args: a[2:]})
        sys.exit(rc if type(rc) == "int" else AGAIN)
    catch e:
        io.eprint(f"Error: {lua.error_text(e)}")
        sys.exit(1)
