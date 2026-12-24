# love.joystick of a Lua game: mapping strings (compared with LÖVE 11.5), and the events and state of a device that the test makes up
import lovelua
let guid = "030000005e0400008e02000014010000"
let map = guid .. ",Pad,a:b0,b:b1,x:b2,dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,leftx:a0,lefty:a1,lefttrigger:a2,righttrigger:b3,"
let pad = ["Pad", guid, 1118, 654, 276, 3, 4, 1, map, true]
func ev(...e):
    return {"type": "joystick", "event": e}
lovelua.play("tests/cases/love/joystick", {backend: "headless", frames: 30, events: {
    1: [ev(7, "added", ...pad), ev(8, "added", "Wheel", "0300", 1, 2, 3, 1, 1, 0, "", false)],
    3: [ev(7, "axis", 0, 16384), ev(7, "axis", 0, 16384), ev(7, "axis", 1, -32768), ev(7, "axis", 2, 0), ev(7, "button", 0, 1), ev(7, "button", 3, 1), ev(7, "hat", 0, 9), ev(8, "button", 0, 1)],
    5: [ev(7, "button", 0, 0), ev(7, "hat", 0, 1), ev(7, "axis", 0, 100), ev(7, "axis", 2, -32768)],
    9: [ev(7, "axis", 1, 20000), ev(7, "axis", 1, -20000), ev(7, "removed")],
    11: [ev(9, "added", ...pad)]}})
