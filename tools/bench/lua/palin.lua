local byte, floor = string.byte, math.floor
local function run()
  local parts, x = {}, 7
  for i = 1, 2000 do
    -- (x * 1103515245 + 12345) mod 2^31 without losing bits
    local hi, lo = floor(x / 65536), x % 65536
    x = ((hi * 1103515245 % 32768) * 65536 + lo * 1103515245 + 12345) % 2147483648
    parts[i] = floor(x / 65536) % 2 == 0 and "a" or "b"
  end
  local s = table.concat(parts)
  local n, total = #s, 0
  for r = 1, 1500 do
    for c = 0, 2 * n - 2 do
      local i = floor(c / 2)
      local j = i + c % 2
      while i >= 0 and j < n and byte(s, i + 1) == byte(s, j + 1) do
        total = total + 1
        i = i - 1
        j = j + 1
      end
    end
  end
  print(total)
end
run()
