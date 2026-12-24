local sqrt, floor = math.sqrt, math.floor
local function run()
  local s = 0.0
  for i = 0, 1999999 do
    local x = i % 100
    s = s + sqrt(x ^ 2 + 1) + floor(x / 7) + x % 3 ^ 2
  end
  print(s)
end
run()
