local function run()
  local n, total = 30, 0
  for r = 0, 249 do
    local cap = {}
    for i = 0, n - 1 do
      cap[i] = {}
      for j = 0, n - 1 do cap[i][j] = (i ~= j and (i + j) % 3 ~= 0) and (i * 7 + j * 13 + r) % 11 or 0 end
    end
    local flow = 0
    while true do
      local par, q, h, t = {}, {0}, 1, 1
      for i = 0, n - 1 do par[i] = -1 end
      par[0] = 0
      while h <= t and par[n - 1] < 0 do
        local u = q[h]
        h = h + 1
        for v = 0, n - 1 do
          if par[v] < 0 and cap[u][v] > 0 then par[v] = u; t = t + 1; q[t] = v end
        end
      end
      if par[n - 1] < 0 then break end
      local f, v = 1000000, n - 1
      while v ~= 0 do local u = par[v]; if cap[u][v] < f then f = cap[u][v] end; v = u end
      v = n - 1
      while v ~= 0 do local u = par[v]; cap[u][v] = cap[u][v] - f; cap[v][u] = cap[v][u] + f; v = u end
      flow = flow + f
    end
    total = total + flow
  end
  print(total)
end
run()
