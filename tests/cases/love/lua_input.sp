# love.mouse, system, touch, timer, event of a Lua game, then window events reaching its callbacks, and a love.run of its own with LÖVE's inside
import lovelua
lovelua.play("tests/cases/love/input", {backend: "headless", frames: 20})
