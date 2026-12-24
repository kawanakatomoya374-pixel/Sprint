local function run()
  local grid = {}
  for y = 0, 119 do for x = 0, 119 do grid[x .. "," .. y] = (x * y) % 7 end end
  local s = 0
  for r = 1, 30 do
    for y = 1, 118 do
      for x = 1, 118 do s = s + grid[(x - 1) .. "," .. y] + grid[(x + 1) .. "," .. y] end
    end
  end
  local n = 0
  for _ in pairs(grid) do n = n + 1 end
  print(s, n)
end
run()
