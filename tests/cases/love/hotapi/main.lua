local g, m, k = love.graphics, love.math, love.keyboard
local function p(...) local t = {...} for i = 1, select("#", ...) do local v = t[i] t[i] = type(v) == "number" and ("%.6g"):format(v) or tostring(v) end print(table.concat(t, " ")) end
-- the numbers of love.math.random, one by one and in compiled loops, and the state in between
m.setRandomSeed(5)
local x = 0
for i = 1, 1000 do
  x = x + m.random(100)
  if i % 97 == 0 then local s = m.getRandomState() local v = m.random() m.setRandomState(s) assert(v == m.random()) p(s, v) end
end
p(x)
local function sum(n) local a, b, c, d = 0, 0, 0, 0 for i = 1, n do a = a + m.random() b = b + m.random(10) c = c + love.math.random(-10, 10) if m.random(1, 50) == 7 then d = d + m.random(3) end end return a, b, c, d end
p(sum(3000)) p(sum(3001)) p(sum(3)) p(m.getRandomState())
m.setRandomSeed(1, 2) p(m.getRandomSeed()) p(m.random(), m.randomNormal(), m.randomNormal(2, 5), m.random(2.5), m.random(7, 9))
p(pcall(m.random, 3, 1))
local rg = m.newRandomGenerator(3)
local function gen(n) local s = 0 for i = 1, n do s = s + rg:random(6) + rg:random() end return s end
p(gen(2000)) p(rg:getState()) p(m.random(5))
-- an upvalue that the loop reads, and one that it writes; closures of one function with cells of their own
local floor, count = math.floor, 0
local function up(n) local s = 0 for i = 1, n do s = s + floor(i / 3) count = count + 1 end return s end
p(up(3000), count) floor = math.ceil p(up(3000), count) floor = function(v) return v * 2 end p(up(300), count) p(up(3000), count)
local function maker(step) local total = 0 return function(n) for i = 1, n do total = total + step end return total end end
local one, two = maker(1), maker(2.5) for i = 1, 5 do one(500) two(300) end p(one(1), two(1))
-- transforms
local function where(...) return g.transformPoint(...) end
local function turns(n) for i = 1, n do g.push() g.translate(i % 30, 2) g.rotate(.1) g.scale(2, i % 3 + 1) g.scale(2) if i == n then p(where(3, 4)) end g.pop() end end
turns(2000) p(where(3, 4)) g.push("all") g.translate(5, 6) g.setColor(.5, .25, 1) g.push() g.origin() p(where(1, 1)) g.pop() p(where(1, 1)) p(g.getStackDepth()) g.pop() p(where(1, 1)) p(g.getColor())
g.translate("3", "4") p(where(0, 0)) g.scale() p(where(1, 1)) g.origin() p(where(1, 1))
-- colours, blend modes
local c = {.1, .2, .3}
for i = 1, 3000 do g.setColor(c) end p(g.getColor()) for i = 1, 3000 do g.setColor(1, i / 3000, 0, .5) end p(g.getColor())
g.setColor(3, -1, .5) p(g.getColor()) g.setColor("1", ".5", 0) p(g.getColor())
for i = 1, 3000 do g.setBlendMode(i % 2 == 0 and "alpha" or "add") end p(g.getBlendMode()) g.setBlendMode("multiply", "premultiplied") p(g.getBlendMode())
p(pcall(g.setBlendMode, "multiply") == false, pcall(g.setBlendMode, "zork") == false, pcall(g.setBlendMode, "alpha", "zork") == false) p(g.getBlendMode()) g.setBlendMode("alpha")
-- noise takes one to four numbers
local n = 0 for i = 1, 2000 do n = n + m.noise(i * .1, .5) end p(n, m.noise(.3), m.noise(.3, .7), m.noise(.3, .7, 1.2), m.noise(.3, .7, 1.2, 5.5), m.noise(.3, nil), pcall(m.noise) == false)
-- keys
local down = 0 for i = 1, 3000 do if k.isDown("left") or k.isDown("a", "b") or k.isDown("a", "b", "c", "d") or k.isDown({"x", "y"}) then down = down + 1 end end p(down, pcall(k.isDown, "a", "zork") == false, pcall(k.isDown, "zork") == false)
-- sprite batches
local im = g.newImage(love.image.newImageData(16, 16)) local q, sb = g.newQuad(0, 0, 8, 8, 16, 16), g.newSpriteBatch(im, 20)
for i = 1, 500 do sb:add(q, i % 30, 5) end p(sb:getCount(), sb:add(q), sb:add(1, 2), sb:add(q, m.newTransform(1, 2)), sb:add(m.newTransform(3, 4)), sb:add(q, 1, nil, 3)) sb:set(3, q, 5, 5) p(sb:getCount(), pcall(sb.add, sb, q, "x") == false, pcall(sb.add, sb, nil, 3) == false)
sb:clear() p(sb:getCount(), sb:add(1, 2, 0, 3)) sb:setColor(1, 0, 0) p(sb:add(q, 1, 2))
-- a shader set and taken away, canvases in turn, the text of a frame
local cv, t = g.newCanvas(32, 32), 0
function love.draw()
  t = t + 1
  for i = 1, 40 do g.setCanvas(cv) g.clear(0, 0, 0, 0) g.setColor(1, 1, 1) g.push() g.translate(i % 20, 3) g.rectangle("fill", 0, 0, 4, 4) g.pop() g.draw(sb) g.setCanvas() g.draw(cv, i, 0) g.print("a", i, 40) g.flushBatch() end
  if t == 3 then
    p(g.getCanvas() == nil) local d = cv:newImageData() p(d:getPixel(1, 4)) p(d:getPixel(30, 30)) love.event.quit()
  end
end
