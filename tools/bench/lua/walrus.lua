local function run()
  local a, s = {}, 0
  for i = 0, 999 do a[i] = (i * 37) % 101 end
  for r = 1, 15000 do
    local i = 0
    while true do
      local v = a[i]
      if not (v >= 0 and i < 998) then break end
      if v >= 20 and v < 80 then s = s + v end
      i = i + 1
    end
  end
  print(s)
end
run()
