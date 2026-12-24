local function total(...)
  local s = 0
  for i = 1, select("#", ...) do s = s + select(i, ...) end
  return s
end
local function pass_on(...) return total(...) end
local s = 0
for i = 0, 1999999 do s = s + pass_on(i, 1, 2, 3, 4) end
print(s)
