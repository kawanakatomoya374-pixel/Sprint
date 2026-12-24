local sqrt = math.sqrt
local function run()
  local bs = {}
  for i = 0, 79 do bs[i + 1] = {x = (i * 37) % 100 * 1.0, y = (i * 53) % 100 * 1.0, vx = (i % 5 - 2) * 0.1, vy = (i % 7 - 3) * 0.1} end
  for t = 1, 1000 do
    for i = 1, #bs do
      local b, cx, cy, n = bs[i], 0, 0, 0
      for j = 1, #bs do
        local o = bs[j]
        if o ~= b then
          local dx, dy = o.x - b.x, o.y - b.y
          if dx * dx + dy * dy < 400 then cx = cx + dx; cy = cy + dy; n = n + 1 end
        end
      end
      if n > 0 then b.vx = b.vx + cx / n * 0.001; b.vy = b.vy + cy / n * 0.001 end
      local sp = sqrt(b.vx * b.vx + b.vy * b.vy)
      if sp > 1 then b.vx = b.vx / sp; b.vy = b.vy / sp end
    end
    for i = 1, #bs do local b = bs[i]; b.x = (b.x + b.vx) % 100; b.y = (b.y + b.vy) % 100 end
  end
  local s = 0
  for i = 1, #bs do s = s + bs[i].x + bs[i].y end
  print(string.format("%.17g", s))
end
run()
