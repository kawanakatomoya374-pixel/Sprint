function love.run()
  if love.load then love.load(love.arg) end
  if love.timer then love.timer.step() end
  local dt = 0
  return function()
    love.event.pump()
    for name, a, b, c, d, e, f in love.event.poll() do
      if name == "quit" then
        if not love.quit or not love.quit() then return a or 0 end
      end
      if love.handlers[name] then love.handlers[name](a, b, c, d, e, f) end
    end
    dt = love.timer.step()
    if love.update then love.update(dt) end
    if love.graphics and love.graphics.isActive() then
      love.graphics.origin()
      love.graphics.clear(love.graphics.getBackgroundColor())
      if love.draw then love.draw() end
      love.graphics.present()
    end
    love.timer.sleep(0.001)
  end
end
local n = 0
function love.load() print("custom run") end
function love.update(dt) n = n + dt end
function love.draw() love.graphics.setColor{1, 1, 0}; love.graphics.rectangle("fill", 1, 1, 50, 50) end
function love.keypressed(k) print("got", k, string.format("%.3f", n)); if k == "escape" then love.event.quit(4) end end
