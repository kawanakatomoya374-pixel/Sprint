local function run()
  local s = 0
  for r = 0, 2999 do
    local a = {}
    for x = 0, 39 do for y = 0, 39 do if (x + y + r) % 3 == 0 then a[#a + 1] = x * y end end end
    s = s + #a + a[#a]
  end
  print(s)
end
run()
