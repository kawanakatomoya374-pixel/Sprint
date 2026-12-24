local seed, check = 13, 0
for rep = 1, 150 do
  local n = 5000
  local adj, deg = {}, {}
  for i = 0, n - 1 do adj[i] = {}; deg[i] = 0 end
  for e = 1, 15000 do
    seed = (seed * 16807) % 2147483647
    local a = seed % (n - 1)
    seed = (seed * 16807) % 2147483647
    local b = a + 1 + seed % (n - a - 1)
    adj[a][#adj[a] + 1] = b
    deg[b] = deg[b] + 1
  end
  local q = {}
  for i = 0, n - 1 do if deg[i] == 0 then q[#q + 1] = i end end
  local h = 1
  while h <= #q do
    local v = q[h]; h = h + 1
    for _, w in ipairs(adj[v]) do
      deg[w] = deg[w] - 1
      if deg[w] == 0 then q[#q + 1] = w end
    end
  end
  check = (check * 31 + q[math.floor(n / 2) + 1] + #q) % 1000003
end
print(check)
