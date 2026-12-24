# love.image.newImageData of a Lua game: TGA, HDR, OpenEXR and PNG with 16 bits. The expected text is what
# LÖVE 11.5 itself prints
import lovelua
lovelua.play("tests/cases/love/pictures", {backend: "headless", frames: 9})
