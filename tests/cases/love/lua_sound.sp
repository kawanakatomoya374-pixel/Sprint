# love.sound and love.audio of a Lua game: decoders, SoundData, the state of Sources, filters and effects. Compared with what LÖVE 11.5 prints
# (it differs where LÖVE loses the buffers of a queueable source by seeking in it before it plays, and in what depends on real time)
import lovelua
lovelua.play("tests/cases/love/sound", {backend: "headless", frames: 9})
