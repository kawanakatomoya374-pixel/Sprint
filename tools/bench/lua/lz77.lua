local floor = math.floor
local function run()
  local data, n = {}, 3000
  for i = 0, n - 1 do data[i] = (floor(i * i / 7) + floor(i / 5)) % 11 end
  local total = 0
  for r = 1, 40 do
    local i = 0
    while i < n do
      local best, at = 0, 0
      local j = i > 64 and i - 64 or 0
      while j < i do
        local k = 0
        while i + k < n and k < 18 and data[j + k] == data[i + k] do k = k + 1 end
        if k > best then best = k; at = i - j end
        j = j + 1
      end
      if best >= 3 then total = total + at + best; i = i + best
      else total = total + data[i]; i = i + 1 end
    end
  end
  print(total)
end
run()
