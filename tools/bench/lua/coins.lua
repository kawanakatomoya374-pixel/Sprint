local coins = {1, 5, 10, 25, 50, 100}
local total = 0
for rep = 0, 149 do
  local n = 50000
  local ways, best = {}, {}
  for i = 0, n do ways[i] = 0; best[i] = 1000000 end
  ways[0] = 1; best[0] = 0
  for _, c in ipairs(coins) do
    for v = c, n do
      ways[v] = (ways[v] + ways[v - c]) % 1000000007
      if best[v - c] + 1 < best[v] then best[v] = best[v - c] + 1 end
    end
  end
  total = (total + ways[n] + best[n - rep]) % 1000000007
end
print(total)
