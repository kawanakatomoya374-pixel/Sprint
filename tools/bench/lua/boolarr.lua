local function run()
  local n, on = 2000, {}
  for i = 0, n do on[i] = false end
  for r = 1, 150 do
    for step = 1, n do for i = step, n, step do on[i] = not on[i] end end
  end
  local c, lights = 0, {}
  for i = 0, 999 do lights[i] = i % 3 == 0 end
  for r = 1, 8000 do for i = 0, 999 do if lights[i] then c = c + 1 end end end
  for i = 0, n do if on[i] then c = c + 1 end end
  print(c)
end
run()
