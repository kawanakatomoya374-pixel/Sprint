local function run()
  local a = {}
  for i = 0, 1999 do a[i + 1] = (i * 37) % 101 end
  local best = 0
  for r = 0, 199 do
    for i = 1, #a - 16 do
      local w = {}
      for j = 0, 15 do w[j + 1] = a[i + j] end
      local s = w[1] + w[16] + #w + r
      if s > best then best = s end
    end
  end
  print(best)
end
run()
