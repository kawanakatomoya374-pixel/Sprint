local function run()
  local s = 0
  for r = 1, 5 do
    local a = {}
    for i = 0, 999999 do a[#a + 1] = i * 2 end
    for i = 1, #a do s = s + a[i] end
  end
  print(s)
end
run()
