local bxor, lshift, rshift, band = bit.bxor, bit.lshift, bit.rshift, bit.band
local function run()
  local x, b = 2463534242, {}
  x = bit.tobit(x)
  for i = 0, 15 do b[i] = 0 end
  for i = 1, 15000000 do
    x = bxor(x, lshift(x, 13))
    x = bxor(x, rshift(x, 17))
    x = bxor(x, lshift(x, 5))
    local k = band(x, 15)
    b[k] = b[k] + 1
  end
  print(string.format("%.0f", x % 4294967296), b[0], b[7])
end
run()
