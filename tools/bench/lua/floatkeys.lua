local function run()
  local t, s = {}, 0
  for i = 0, 999 do t[i * 0.5 + 0.25] = i end
  for r = 1, 5000 do for i = 0, 999 do s = s + t[i * 0.5 + 0.25] end end
  print(s)
end
run()
