local n, seed, acc = 120, 37, 0.0
for rep = 1, 120 do
  local a = {}
  for i = 1, n do
    local row = {}
    for j = 1, n do seed = (seed * 16807) % 2147483647; row[j] = (seed % 2000 - 1000) / 1000.0 end
    a[i] = row
  end
  local logdet = 0.0
  for c = 1, n do
    local p = c
    for r = c + 1, n do if math.abs(a[r][c]) > math.abs(a[p][c]) then p = r end end
    a[c], a[p] = a[p], a[c]
    local pivot = a[c][c]
    logdet = logdet + math.abs(pivot)
    for r = c + 1, n do
      local f = a[r][c] / pivot
      local rr, rc = a[r], a[c]
      for j = c, n do rr[j] = rr[j] - f * rc[j] end
    end
  end
  acc = acc + logdet
end
print(acc)
