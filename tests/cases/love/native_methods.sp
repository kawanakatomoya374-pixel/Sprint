# methods of host objects from Lua code, hot enough to be compiled: receivers and callees that change, methods as values, errors
import lua
import love
let G = lua.G
G["P"] = {newWorld: love.physics.newWorld, newBody: love.physics.newBody, newCircleShape: love.physics.newCircleShape, newFixture: love.physics.newFixture}
lua.run('''
local w = P.newWorld(0, 0)
local list = {}
for i = 1, 8 do list[i] = P.newBody(w, i, 2 * i, 'dynamic') end
local function sum(l, n)
  local s = 0
  for k = 1, n do for i = 1, #l do s = s + l[i]:getX() l[i]:setLinearVelocity(k, i) local x, y = l[i]:getPosition() s = s + y end end
  return s
end
print(sum(list, 500), list[3]:getLinearVelocity())
-- other kinds of objects take the same call
local mixed = {list[1], {getX = function(self) return 100 end, setLinearVelocity = function() end, getPosition = function() return 1, 2 end}, list[2]}
print(sum(mixed, 500))
local function radius(o) local s = 0 for i = 1, 300 do s = s + o:getRadius() end return s end
print(radius(P.newCircleShape(2)), pcall(radius, list[1]))
-- methods as values, and with a receiver they do not take
local get = list[2].getX
local t = 0
for i = 1, 300 do t = t + get(list[2]) end
print(t, pcall(get, 5), pcall(get, P.newCircleShape(1)), pcall(list[1].type))
print(getmetatable(list[1]) == getmetatable(list[2]), getmetatable(list[1]).__index.getX == get, list[1].nothing)
getmetatable(list[1]).twice = function(b) return 2 * b:getX() end
t = 0
for i = 1, 300 do t = t + list[4]:twice() end
print(t, tostring(list[1]):match('^%a+'), type(list[1]))
-- an object destroyed while a compiled loop uses it
local ok, e = pcall(function() for i = 1, 400 do if i == 350 then list[5]:destroy() end t = t + list[5]:getX() end end)
print(ok, t, (tostring(e):gsub('^.-: ', '')))
-- collision callbacks inside a loop that is compiled
local hits = 0
w:setCallbacks(function(a, b, c) hits = hits + 1 end)
for i = 1, 8 do if i ~= 5 then P.newFixture(list[i], P.newCircleShape(10)) end end
for i = 1, 200 do w:update(0.001) hits = hits + 0 end
print(hits > 5, w:getBodyCount())
''')
