local bit = require "bit"
local band, bxor, rshift, byte = bit.band, bit.bxor, bit.rshift, string.byte
local function run()
  local tab = {}
  for i = 0, 255 do
    local c = i
    for j = 1, 8 do
      if band(c, 1) == 1 then c = bxor(rshift(c, 1), 0xEDB88320) else c = rshift(c, 1) end
    end
    tab[i] = c
  end
  local s = "The quick brown fox jumps over the lazy dog. "
  local c = -1
  for r = 1, 250000 do
    for i = 1, #s do c = bxor(tab[band(bxor(c, byte(s, i)), 255)], rshift(c, 8)) end
  end
  c = bxor(c, -1)
  print(string.format("%.0f", c % 4294967296))
end
run()
