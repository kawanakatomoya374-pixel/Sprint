local sin = math.sin
local function simpson(f, a, b, n)
  local h = (b - a) / n
  local s = f(a) + f(b)
  for i = 1, n - 1 do s = s + f(a + i * h) * (i % 2 == 1 and 4 or 2) end
  return s * h / 3
end
local t = 0
for r = 1, 600 do
  t = t + simpson(function(x) return x * x * x - x end, 0.0, 2.0, 2000)
  t = t + simpson(function(x) return 1.0 / (1.0 + x * x) end, 0.0, 1.0, 2000)
  t = t + simpson(function(x) return sin(x) end, 0.0, 3.0, 2000)
end
print(string.format("%.17g", t))
