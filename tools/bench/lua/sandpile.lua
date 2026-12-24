local floor = math.floor
local function run()
  local n, g = 41, {}
  for i = 0, n * n - 1 do g[i] = 0 end
  g[20 * n + 20] = 24000
  local steps, active = 0, true
  while active do
    active = false
    for y = 1, n - 2 do
      for x = 1, n - 2 do
        local i = y * n + x
        local v = g[i]
        if v >= 4 then
          local k = floor(v / 4)
          g[i] = v % 4
          g[i - 1] = g[i - 1] + k
          g[i + 1] = g[i + 1] + k
          g[i - n] = g[i - n] + k
          g[i + n] = g[i + n] + k
          active = true
          steps = steps + 1
        end
      end
    end
  end
  print(steps, g[20 * n + 20], g[10 * n + 12])
end
run()
