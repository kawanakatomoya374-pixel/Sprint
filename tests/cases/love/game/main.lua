local Ball = require "ball"
local balls = {}
local canvas = love.graphics.newCanvas(32, 32)
local log = {}
function love.load(arg)
  print("load", #arg, arg[1], love.graphics.getWidth(), love.window.getTitle(), love.filesystem.getIdentity())
  math.randomseed(1)
  for i = 1, 5 do balls[i] = Ball.new(50 + i * 20, 60, 60 * i, 40 * i) end
  canvas:renderTo(function() love.graphics.polygon("fill", {0, 0, 32, 0, 16, 32}) end)
  local w, lines = love.graphics.getFont():getWrap("hello wide world of wrapping text", 80)
  print(w, #lines, lines[1], type(canvas), canvas:type(), canvas:typeOf("Drawable"))
  love.filesystem.write("save.txt", "a\nb\nc")
  for l in love.filesystem.lines("save.txt") do io.write(l, ",") end
  print(love.filesystem.read("save.txt"))
  print(love.filesystem.getInfo("save.txt").type, love.filesystem.getInfo("nope"))
  for _, f in ipairs(love.filesystem.getDirectoryItems("")) do io.write(f, " ") end
  print()
  local ok, B = pcall(love.filesystem.load("ball.lua")) print(ok, type(B.new), love.filesystem.load("nope.lua"))
  getmetatable(canvas).answer = function(self) return self:getWidth() + 10 end print(canvas:answer(), getmetatable(canvas).__index == getmetatable(canvas))
end
function love.update(dt)
  for _, b in ipairs(balls) do b:update(dt) end
end
function love.draw()
  love.graphics.clear(0.1, 0.1, 0.2)
  for _, b in ipairs(balls) do b:draw() end
  love.graphics.setColor(1, 1, 1)
  love.graphics.draw(canvas, 10, 10)
  love.graphics.print("FPS " .. love.timer.getFPS(), 50, 10)
  love.graphics.printf({{1, 0, 0}, "red ", {0, 1, 0}, "green"}, 0, 150, 320, "center")
end
function love.keypressed(key, sc, rep)
  print("key", key, sc, rep)
  if key == "escape" then love.event.quit(3) end
end
function love.quit() print("bye", math.floor(balls[1].x)) return false end
