local insert, remove = table.insert, table.remove
local function run()
  local s = 0
  for r = 0, 2999 do
    local a = {}
    for i = 0, 59 do insert(a, (i * 7) % (#a + 1) + 1, i) end
    while #a > 10 do s = s + remove(a, (r + #a) % #a + 1) end
  end
  print(s)
end
run()
