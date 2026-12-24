local byte = string.byte
local function run()
  local s = "abcdefghijklmnopqrstuvwxyz0123456789"
  local a, b, h = 1, 0, 0
  for r = 1, 80000 do
    for i = 1, #s do
      local c = byte(s, i)
      a = (a + c) % 65521
      b = (b + a) % 65521
      h = (h * 31 + c) % 1000003
    end
  end
  print(string.format("%.0f", b * 65536 + a), h)
end
run()
