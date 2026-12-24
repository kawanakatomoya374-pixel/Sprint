local Ball = {}
Ball.__index = Ball

function Ball.new(x, y)
    return setmetatable({x = x, y = y, r = 7, vx = 180, vy = -260, trail = {}}, Ball)
end

function Ball:update(dt)
    table.insert(self.trail, 1, {self.x, self.y})
    if #self.trail > 12 then table.remove(self.trail) end
    self.x = self.x + self.vx * dt
    self.y = self.y + self.vy * dt
end

-- bounces off a rectangle; returns true when it was hit
function Ball:hit(b)
    local nx = math.max(b.x, math.min(self.x, b.x + b.w))
    local ny = math.max(b.y, math.min(self.y, b.y + b.h))
    local dx, dy = self.x - nx, self.y - ny
    if dx * dx + dy * dy > self.r * self.r then return false end
    if math.abs(dx) > math.abs(dy) then
        self.vx = dx > 0 and math.abs(self.vx) or -math.abs(self.vx)
    else
        self.vy = dy > 0 and math.abs(self.vy) or -math.abs(self.vy)
    end
    return true
end

function Ball:draw()
    for i, p in ipairs(self.trail) do
        love.graphics.setColor(1, 0.8, 0.3, 0.35 * (1 - i / 13))
        love.graphics.circle("fill", p[1], p[2], self.r * (1 - i / 16))
    end
    love.graphics.setColor(1, 0.95, 0.8)
    love.graphics.circle("fill", self.x, self.y, self.r)
end

return Ball
