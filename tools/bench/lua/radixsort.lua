local band, rshift = bit.band, bit.rshift
local function run()
  local s = 0
  for r = 0, 199 do
    local a = {}
    for i = 0, 4999 do a[i] = (i * 1103515 + r * 12345) % 1000003 end
    local shift = 0
    while shift < 20 do
      local count, out = {}, {}
      for i = 0, 256 do count[i] = 0 end
      for i = 0, 4999 do local d = band(rshift(a[i], shift), 255) + 1; count[d] = count[d] + 1 end
      for i = 0, 255 do count[i + 1] = count[i + 1] + count[i] end
      for i = 0, 4999 do out[i] = 0 end
      for i = 0, 4999 do
        local v = a[i]
        local d = band(rshift(v, shift), 255)
        out[count[d]] = v
        count[d] = count[d] + 1
      end
      a = out
      shift = shift + 8
    end
    s = s + a[100] + a[4000]
  end
  print(s)
end
run()
