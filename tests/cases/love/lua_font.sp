# love.font and text of a Lua game: rasterizers, glyph data, image fonts, BMFont, wrapping, alignment, coloured text. The expected text is what
# LÖVE 11.5 itself prints, but for a few pixels
import lovelua
lovelua.play("tests/cases/love/font", {backend: "headless", frames: 9})
