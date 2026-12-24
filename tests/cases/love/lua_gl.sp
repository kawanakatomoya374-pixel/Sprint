# love.graphics of a Lua game: shaders, stencil, depth, meshes with their own attributes, several canvases. The expected text is what
# LÖVE 11.5 itself prints, but for a few pixels
import lovelua
lovelua.play("tests/cases/love/gl", {backend: "headless", frames: 9})
