local function move(world, dt)
  local pos, vel = world.pos, world.vel
  for id = 1, 500 do
    local v = vel[id]
    if v then local p = pos[id]; p.x = p.x + v.x * dt; p.y = p.y + v.y * dt end
  end
end
local function bounce(world)
  local pos, vel = world.pos, world.vel
  for id = 1, 500 do
    local v = vel[id]
    if v then
      local p = pos[id]
      if p.x < 0 or p.x > 100 then v.x = -v.x end
      if p.y < 0 or p.y > 100 then v.y = -v.y end
    end
  end
end
local w = {pos = {}, vel = {}}
for i = 0, 499 do
  w.pos[i + 1] = {x = i % 100 * 1.0, y = i % 77 * 1.0}
  if i % 3 ~= 0 then w.vel[i + 1] = {x = (i % 5 - 2) * 1.0, y = (i % 3 - 1) * 2.0} end
end
for t = 1, 6000 do move(w, 0.5); bounce(w) end
local s = 0
for id = 1, 500 do s = s + w.pos[id].x + w.pos[id].y end
print(string.format("%.17g", s))
