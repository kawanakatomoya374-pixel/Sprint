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
import gfx
import compress
import coroutine
import fs
import image as images
import math as mth
import str
import sys as sysm
import table
import time
import _ttf
import typed
import _snd
import _joy
import window as winlib
import lovefont
import _love
import _phys
import _ldata
import _gl
import archive

func fail(msg):
    throw error("LoveError", msg)
func unsupported(what):
    throw error("LoveError", what .. " is not supported by Sprint's love module")
const f32 = _love.f32      # as LÖVE keeps its numbers: rounded to floats of 32 bits, a number or those of an array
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

export let callbacks = {}
