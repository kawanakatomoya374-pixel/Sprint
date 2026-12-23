local function run()
  local s = 0
  for r = 0, 1499 do
    local t = {}
    for i = 0, 499 do t[i * 7 + r] = i end
    for i = 0, 3499, 7 do local v = t[i + r] if v ~= nil then s = s + v end end
  end
  print(s)
end
run()
