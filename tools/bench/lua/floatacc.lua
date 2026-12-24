local function f(x) return 4.0 / (1.0 + x * x) end
local function integrate(a, b, n)
  local h = (b - a) / n
  local s = (f(a) + f(b)) / 2.0
  for i = 1, n - 1 do s = s + f(a + i * h) end
  return s * h
end
local function run()
  local t = 0.0
  for r = 1, 150 do t = t + integrate(0.0, 1.0, 300000) end
  print(t)
end
run()
