local function run()
  local s = 0
  for i = 0, 4999999 do
    local a, b, c = i % 2 == 0, i % 3 == 0, i % 5 == 0
    if (a and not b) or (c and b) then s = s + 1 elseif a or b or c then s = s + 2 end
    local m = i % 100
    if 10 < m and m < 20 then s = s + 3 end
  end
  print(s)
end
run()
