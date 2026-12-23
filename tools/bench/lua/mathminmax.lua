local abs, max, min, floor = math.abs, math.max, math.min, math.floor
local function run()
  local s = 0
  for i = 0, 9999999 do
    local x = i % 1000 - 500
    s = s + abs(x) + max(x, 10) + min(x, -10) + floor(x / 3)
  end
  print(s)
end
run()
