local function pair(i) return {i % 100, i % 37} end
local function run()
  local a, b, s = 0, 1, 0
  for i = 0, 4999999 do
    local p = pair(i)
    local x, y = p[1], p[2]
    a, b = b, (a + x + y) % 10007
    s = s + a
  end
  print(a, b, s)
end
run()
