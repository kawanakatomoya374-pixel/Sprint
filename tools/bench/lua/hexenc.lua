local band, rshift, byte = bit.band, bit.rshift, string.byte
local function run()
  local digits, hex, data = "0123456789abcdef", {}, {}
  for i = 0, 15 do hex[i] = digits:sub(i + 1, i + 1) end
  for i = 0, 1023 do data[i + 1] = (i * 37 + 11) % 256 end
  local total = 0
  for r = 1, 1200 do
    local out, n = {}, 0
    for _, b in ipairs(data) do
      out[n + 1] = hex[rshift(b, 4)]
      out[n + 2] = hex[band(b, 15)]
      n = n + 2
    end
    local s = table.concat(out)
    for i = 1, #s, 2 do
      local h, l = byte(s, i, i + 1)
      total = total + (h < 58 and h - 48 or h - 87) * 16 + (l < 58 and l - 48 or l - 87)
    end
  end
  print(total)
end
run()
