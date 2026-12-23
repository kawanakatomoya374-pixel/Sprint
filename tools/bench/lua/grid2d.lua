local floor = math.floor
local function run()
  local n = 80
  local g, h = {}, {}
  for y = 0, n - 1 do
    g[y], h[y] = {}, {}
    for x = 0, n - 1 do g[y][x] = (x * y) % 100 h[y][x] = 0 end
  end
  for it = 1, 1200 do
    for y = 1, n - 2 do
      for x = 1, n - 2 do h[y][x] = floor((g[y - 1][x] + g[y + 1][x] + g[y][x - 1] + g[y][x + 1]) / 4) + 1 end
    end
    g, h = h, g
  end
  local s = 0
  for y = 0, n - 1 do for x = 0, n - 1 do s = s + g[y][x] end end
  print(s)
end
run()
