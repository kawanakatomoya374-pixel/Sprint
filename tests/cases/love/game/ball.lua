local Ball = {}
Ball.__index = Ball
function Ball.new(x, y, vx, vy)
  return setmetatable({x = x, y = y, vx = vx, vy = vy, color = {1, 0.5, 0}}, Ball)
end
function Ball:update(dt)
  self.x = self.x + self.vx * dt
  self.y = self.y + self.vy * dt
  local w, h = love.graphics.getDimensions()
  if self.x < 10 or self.x > w - 10 then self.vx = -self.vx end
  if self.y < 10 or self.y > h - 10 then self.vy = -self.vy end
end
function Ball:draw()
  love.graphics.setColor(self.color)
  love.graphics.circle("fill", self.x, self.y, 10)
end
return Ball
