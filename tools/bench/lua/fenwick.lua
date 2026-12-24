local band = bit.band
local function run()
  local n, total = 4096, 0
  for r = 0, 199 do
    local t = {}
    for i = 0, n do t[i] = 0 end
    for i = 0, n - 1 do
      local v = (i * 2654435 + r * 7) % n
      local k, c = v + 1, 0
      while k > 0 do c = c + t[k]; k = k - band(k, -k) end
      total = total + i - c
      k = v + 1
      while k <= n do t[k] = t[k] + 1; k = k + band(k, -k) end
    end
  end
  print(total)
end
run()
