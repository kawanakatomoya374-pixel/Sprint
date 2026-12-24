local function run()
  local cities = {"oslo", "rome", "lima", "cairo", "delhi", "paris", "tokyo", "quito"}
  local total = 0
  for r = 0, 999 do
    local groups = {}
    for i = 0, 1999 do
      local c = cities[(i * 7 + r) % 8 + 1]
      local g = groups[c]
      if g == nil then g = {}; groups[c] = g end
      g[#g + 1] = i
    end
    for k, g in pairs(groups) do
      local m = 0
      for i = 1, #g do if g[i] > m then m = g[i] end end
      total = total + m + #g
    end
  end
  print(total)
end
run()
