# love.thread of a Lua game: channels, workers with Lua states of their own, errors in threads. The expected text is what LÖVE 11.5 prints but for
# the wording of three Lua errors
import lovelua
lovelua.play("tests/cases/love/thread", {backend: "headless", frames: 60})
