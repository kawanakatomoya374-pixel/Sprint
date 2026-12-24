# love: the LÖVE (love2d.org, version 11) programming interface for Sprint: a window, a frame loop with callbacks, and drawing by a software
# rasteriser. The functions have LÖVE's names, argument orders and meanings; where LÖVE returns several values they come as an array.
#
#   import love
#   let g = love.graphics
#   let x = 0.0
#   func update(dt):
#       x += 100 * dt
#   func draw():
#       g.setColor(1, 0.5, 0)
#       g.circle("fill", x, 100, 20)
#   love.run({update: update, draw: draw}, {width: 640, height: 480, title: "demo"})     # sprint run --allow-window demo.sp
#
# Callbacks: load update draw keypressed keyreleased textinput mousepressed mousereleased mousemoved wheelmoved focus resize quit; each may
# take fewer parameters than LÖVE passes. They can also be assigned one by one: love.callbacks.draw = ...
# Not provided: shaders, stencils, physics, threads, video, joysticks; sounds are tracked but silent.
import gfx
import fs
import image as images
import math as mth
import str
import sys as sysm
import table
import time
import ttf
import typed
import wav
import window as winlib
import lovefont
import _love

func fail(msg):
    throw error("LoveError", msg)
func unsupported(what):
    throw error("LoveError", what .. " is not supported by Sprint's love module")
# lists may also be tables with the keys 1, 2, ... (Lua's); for a Lua program lists are returned like that
let lua_mode = false
func listed(v):
    return _love.table(v) if lua_mode else v
func stepped(v):      # what `for x in f()` runs over in Lua: a function that gives the next element
    if not lua_mode:
        return v
    let i = 0
    func next_one():
        i += 1
        return v[i - 1] if i <= len(v) else nil
    return next_one
export func set_lua(on):
    lua_mode = on
export func text(b):
    return text_of(b)
func to_rad(v):
    return v * mth.pi / 180.0
func numf(v):
    return to_float(v)

# a file system of the program: its source directory (read only), a save directory in front of it, or one in memory when none is given
class Files:
    let source = nil
    let save = nil
    let identity = ""
    let mem = {}
    let dirs = {}
    func init(self):
        self.mem = {}
        self.dirs = {}
    func clean(self, name):
        let out = []
        for part in name.replace("\\", "/").split("/"):
            if part == "" or part == ".":
                continue
            if part == "..":
                return nil
            out.append(part)
        return out.join("/")
    # the real path of a file that can be read, or nil
    func locate(self, name):
        let p = self.clean(name)
        if p == nil:
            return nil
        for root in [self.save, self.source]:
            if root != nil:
                let full = root if p == "" else root .. "/" .. p
                if fs.exists(full):
                    return full
        return nil
    func bytes(self, name):
        let p = self.clean(name)
        if p != nil and p in self.mem:
            return self.mem[p]
        let full = self.locate(name)
        if full == nil or fs.is_dir(full):
            fail("Could not open file " .. name .. ". Does not exist.")
        return fs.read_bytes(full)
    func has(self, name):
        let p = self.clean(name)
        return p != nil and (p in self.mem or p in self.dirs) or self.locate(name) != nil
    func put(self, name, data, append):
        let p = self.clean(name)
        if p == nil or p == "":
            fail("Could not open file " .. name .. ".")
        let b = data if type(data) != "string" else typed.u8(str.to_bytes(data))
        if append and self.has(name):
            let old = self.bytes(name)
            let both = typed.u8(len(old) + len(b))
            for i in range(len(old)):
                both[i] = old[i]
            for i in range(len(b)):
                both[len(old) + i] = b[i]
            b = both
        if self.save == nil:
            self.mem[p] = b
        else:
            let parts = p.split("/")
            let d = self.save
            for i in range(len(parts) - 1):
                d ..= "/" .. parts[i]
                if not fs.exists(d):
                    fs.make_dir(d)
            fs.write_bytes(self.save .. "/" .. p, b)
        return true

export let files = Files()

# a string of what bytes hold; bytes that are not UTF-8 read as ISO 8859-1
func text_of(b):
    try:
        return str.from_bytes(b)
    catch e:
        let out = []
        for v in b:
            out.append(str.from_codepoint(v))
        return out.join("")

export let callbacks = {}
