# lovelua: plays LÖVE games written in Lua: a directory with main.lua (and conf.lua), or a .love file.
#
#   sprint love mygame/                       # what a player types
#   import lovelua
#   lovelua.play("mygame", {save: "saves"})   # sprint run --allow-window --allow-read=mygame --allow-write=saves play.sp
#
# The Lua code is translated by the lua module and draws through the love module; what those two cannot do (shaders, stencils, physics,
# threads, video, sound output, the ffi) fails with a message that says so when a game uses it.
import fs
import io
import love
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
# the frame loop a game sees when it looks at love.run; it is the love module's own unless the game puts another in its place
func own_run():
    return nil

func setup():
    love.set_lua(true)
    lua.set_reader(read_source)
    for name, part in {"graphics": love.graphics, "audio": love.audio, "sound": love.sound, "system": love.system, "keyboard": love.keyboard,
        "mouse": love.mouse, "window": love.window, "timer": love.timer, "math": love.math, "image": love.image, "filesystem": love.filesystem,
        "event": love.event, "data": love.data, "joystick": love.joystick, "font": love.font, "touch": love.touch, "physics": love.physics, "thread": love.thread}:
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
    let handlers = {}
    for name in events:
        handlers[name] = handler(name)
    api["handlers"] = handlers
    api["threaderror"] = on_threaderror
    api["run"] = own_run
    api["_version"] = "11.5"
    api["_version_major"] = 11
    api["_version_minor"] = 5
    api["_version_revision"] = 0
    api["_os"] = love.system.getOS()
    api["getVersion"] = func(): [11, 5, 0, "Mysterious Mysteries"]
    api["isVersionCompatible"] = func(...v): true
    api["hasDeprecationOutput"] = func(): false
    api["setDeprecationOutput"] = func(on): nil
    G["love"] = api
    G["package"]["loaded"]["love"] = api
    for name in table.keys(api):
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
func on_threaderror(t, message):
    throw error("LuaError", f"Thread error ({t})\n\n{message}")
love.set_threads(thread_code, thread_problem, lua.set_pass_on)

# what a game may set in conf.lua, with LÖVE's defaults
func configure(dir):
    let modules = {}
    for k in ["audio", "data", "event", "font", "graphics", "image", "joystick", "keyboard", "math", "mouse", "physics", "sound", "system", "thread", "timer",
        "touch", "video", "window"]:
        modules[k] = true
    let c = {"identity": false, "appendidentity": false, "version": "11.5", "console": false, "accelerometerjoystick": true, "externalstorage": false,
        "gammacorrect": false, "audio": {"mic": false, "mixwithsystem": true}, "modules": modules,
        "window": {"title": "Untitled", "width": 800, "height": 600, "borderless": false, "resizable": false, "minwidth": 1, "minheight": 1,
        "fullscreen": false, "fullscreentype": "desktop", "vsync": 1, "msaa": 0, "display": 1, "highdpi": false, "usedpiscale": true}}
    if read_source("conf.lua") != nil:
        lua.run_file("conf.lua")
        if api["conf"] != nil:
            api["conf"](c)
    return c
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
        args[i + 1] = a
    args[0] = path
    G["arg"] = args
    let c = configure(path)
    let w = c["window"]
    let id = c["identity"] if type(c["identity"]) == "string" else base_name(path)
    if w:
        o["title"] ??= w["title"]
        o["width"] ??= w["width"]
        o["height"] ??= w["height"]
    o["identity"] = id
    if "save" in o:
        love.files.set_save(f"{o['save']}/{id}", o["save"])
        delete(o, "save")
    love.open(o)
    defer love.close_window()
    lua.run_file("main.lua")
    if api["run"] != own_run and api["run"] != nil:
        o["loop"] = func(pump, present): start_own(pump, present)
    return love.run(nil, o)
func there(path):
    try:
        return fs.exists(path)
    catch e:
        return false
func start_own(pump, present):
    api["event"]["pump"] = pump
    api["graphics"]["present"] = present
    let r = api["run"]()
    return r

# the command line: sprint love DIR [ARGS...]; the first argument is the directory for saved files
export func main():
    let a = [x for x in sys.args]
    try:
        let rc = play(a[1], {save: a[0], args: a[2:]} if a[0] != "" else {args: a[2:]})
        sys.exit(rc)
    catch e:
        io.eprint(f"Error: {lua.error_text(e)}")
        sys.exit(1)
