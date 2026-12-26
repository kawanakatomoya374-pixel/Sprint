-- What large games (Mr. Rescue, Mari0, SNKRX, Techmino) turned out to need. The expected output is that of LÖVE 11.5.
local g, m = love.graphics, love.math
local function show(...)
    local t = {...}
    for i = 1, select("#", ...) do t[i] = type(t[i]) == "number" and ("%.7g"):format(t[i]) or tostring(t[i]) end
    print(table.concat(t, " "))
end
-- numbers where strings are expected
print(string.len(12), string.len(1.5), ("x"):len())
-- a list of triangles, and what is convex
for _, t in ipairs(m.triangulate(0, 0, 10, 0, 10, 10, 5, 5, 0, 10)) do show(unpack(t)) end
print(m.isConvex(0, 0, 4, 0, 4, 4), m.isConvex(0, 0, 10, 0, 10, 10, 5, 5, 0, 10))
-- seeds and states
local r = m.newRandomGenerator(7, 9)
show(r:getSeed()) print(r:getState()) show(r:random(), r:random(6), r:random(-3, 3), r:randomNormal(2, 1))
local s = r:getState() local a = r:random(1000) r:setState(s) print(a == r:random(1000), r:random(1000) ~= nil)
print(pcall(r.setState, r, "zz"))
-- what comes back has gone through single precision
g.setColor(.1, .2, .3, .4) print(("%.12f %.12f %.12f %.12f"):format(g.getColor()))
g.setColor({.7, .6, .5}) print(("%.12f %.12f %.12f %.12f"):format(g.getColor()))
g.setLineWidth(.3) print(("%.12f"):format(g.getLineWidth())) g.setLineWidth(1)
print(("%.9f %.9f %.9f"):format(m.noise(.5), m.noise(.5, 1.25), m.noise(.1, .2, .3)))
-- a directory that is there, a file in the way
love.filesystem.write("f", "1")
print(love.filesystem.createDirectory(""), love.filesystem.createDirectory("a/b"), love.filesystem.createDirectory("f/x"))
love.filesystem.remove("f") love.filesystem.remove("a/b") love.filesystem.remove("a")
-- functions with fewer arguments than they take, called often enough to be compiled; and those of an object and of a texture on one line
local d = love.image.newImageData(8, 8) d:mapPixel(function(x, y) return x / 7, y / 7, 0, 1 end)
local im, tx, q = g.newImage(d), g.newText(g.getFont(), "ab"), g.newQuad(0, 0, 4, 4, 8, 8)
local c = g.newCanvas(64, 64)
g.setCanvas(c) g.clear(0, 0, 0, 1) g.setColor(1, 1, 1)
local depth = 0
for i = 1, 3000 do
    g.push() g.translate(i % 40, i % 30)
    if i % 3 == 0 then g.draw(im) elseif i % 3 == 1 then g.draw(im, q, 1) else g.draw(tx, 0, 0, 0, .5) end
    if i % 500 == 0 then g.push("all") g.setColor(1, 0, 0) g.pop() show(g.getColor()) end
    g.pop()
    depth = depth + g.getStackDepth()
end
g.setCanvas()
print(depth, g.transformPoint(3, 4))
local p = c:newImageData() show(p:getPixel(0, 0)) show(p:getPixel(20, 20)) show(p:getPixel(63, 63))
for i = 1, 2000 do d:setPixel(i % 8, 3, 1, i % 2, .5) end
show(d:getPixel(1, 3)) show(d:getPixel(7, 7)) print(pcall(d.getPixel, d, 8, 0)) print(pcall(d.setPixel, d, -1, 0, 1, 1, 1, 1))
d:setPixel(2, 2, {.2, .4, .6, .8}) show(d:getPixel(2, 2))
print(im:getWidth(), im:getHeight(), im:getDimensions()) print(pcall(im.getWidth, im, 5))
print(love.keyboard.isDown("a"), love.keyboard.isDown("a", "b"), love.mouse.isDown(1), love.mouse.isDown(1, 2)) print(pcall(love.keyboard.isDown, "nokey"))
local f = g.getFont() print(f:getWidth("abc") == f:getWidth("a\nabc"), f:getWidth(12) == f:getWidth("12"), f:getWidth(""))
-- a value that is nil at first compared with a number in a hot loop
local n, gels = 0, {}
for i = 1, 5000 do local t = i % 7 == 0 and {top = 1} or gels if t["top"] == 1 then n = n + 1 elseif t["top"] == 2 then n = n + 100 end end
print(n)
local frames = 0
function love.update() frames = frames + 1 if frames == 3 then love.event.quit() end end
-- a program may put its own function in the place of love.graphics.present
local present, count = g.present, 0
g.present = function() count = count + 1 present() end
function love.quit() print("presented", count) end
-- (unlike LÖVE: there is no real ffi, and a library that asks for it with pcall has to find that out)
print(pcall(require, "ffi") == false, require("ffi").os ~= nil, pcall(require("ffi").load, "zstd") == false)
