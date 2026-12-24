# love.data and love.filesystem of a Lua game, writing into memory. The expected text is what LÖVE 11.5 itself prints
import lovelua
lovelua.play("tests/cases/love/data", {backend: "headless", frames: 2})
