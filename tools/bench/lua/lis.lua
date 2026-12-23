local seed, sum = 17, 0
for rep = 1, 60 do
  local tails = {}
  for i = 0, 29999 do
    seed = (seed * 16807) % 2147483647
    local v = seed % 100000 + i
    local lo, hi = 0, #tails
    while lo < hi do
      local mid = math.floor((lo + hi) / 2)
      if tails[mid + 1] < v then lo = mid + 1 else hi = mid end
    end
    tails[lo + 1] = v
  end
  sum = sum + #tails
end
print(sum)
