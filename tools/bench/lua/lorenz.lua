local function deriv(x, y, z) return 10.0 * (y - x), x * (28.0 - z) - y, x * y - 8.0 / 3.0 * z end
local x, y, z, h = 1.0, 1.0, 1.0, 0.005
for i = 1, 1500000 do
  local a1, b1, c1 = deriv(x, y, z)
  local a2, b2, c2 = deriv(x + a1 * h / 2, y + b1 * h / 2, z + c1 * h / 2)
  local a3, b3, c3 = deriv(x + a2 * h / 2, y + b2 * h / 2, z + c2 * h / 2)
  local a4, b4, c4 = deriv(x + a3 * h, y + b3 * h, z + c3 * h)
  x = x + h * (a1 + 2 * a2 + 2 * a3 + a4) / 6
  y = y + h * (b1 + 2 * b2 + 2 * b3 + b4) / 6
  z = z + h * (c1 + 2 * c2 + 2 * c3 + c4) / 6
end
print(x > -30 and x < 30, y > -40 and y < 40, z > 0 and z < 60)
