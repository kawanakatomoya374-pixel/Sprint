# compressed textures of a Lua game: DDS, KTX, PKM, PVR and ASTC files and random blocks of every format. The expected text is what
# LÖVE 11.5 itself prints, but for a few pixels
import lovelua
lovelua.play("tests/cases/love/blocks", {backend: "headless", frames: 9})
