local function run()
  local t = {}
  for i = 0, 999 do t["k" .. i] = i end
  local s = 0
  for r = 1, 300 do
    for k, v in pairs(t) do s = s + v + #k end
  end
  print(s)
end
run()
