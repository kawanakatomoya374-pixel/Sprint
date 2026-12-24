local seed, xs, ys = 23, {}, {}
for i = 1, 20000 do
  seed = (seed * 16807) % 2147483647; xs[i] = (seed % 100000) / 1000.0
  seed = (seed * 16807) % 2147483647; ys[i] = (seed % 100000) / 1000.0
end
local k = 8
local cx, cy = {}, {}
for i = 1, k do cx[i] = xs[i]; cy[i] = ys[i] end
for it = 1, 100 do
  local sx, sy, n = {}, {}, {}
  for j = 1, k do sx[j] = 0.0; sy[j] = 0.0; n[j] = 0 end
  for i = 1, #xs do
    local x, y = xs[i], ys[i]
    local best, bd = 1, 1000000000.0
    for j = 1, k do
      local dx, dy = x - cx[j], y - cy[j]
      local d = dx * dx + dy * dy
      if d < bd then bd = d; best = j end
    end
    sx[best] = sx[best] + x; sy[best] = sy[best] + y; n[best] = n[best] + 1
  end
  for j = 1, k do if n[j] > 0 then cx[j] = sx[j] / n[j]; cy[j] = sy[j] / n[j] end end
end
local tx, ty = 0.0, 0.0
for j = 1, k do tx = tx + cx[j]; ty = ty + cy[j] end
print(tx, ty)
