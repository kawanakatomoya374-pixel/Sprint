local abs = math.abs
local function run()
  local n, s = 40, 0
  for r = 0, 499 do
    local a = {}
    for i = 0, n - 1 do
      local row = {}
      for j = 0, n do row[j] = ((i * 17 + j * 31 + r) % 23) / 7.0 + (i == j and 10.0 or 0.0) end
      a[i] = row
    end
    for c = 0, n - 1 do
      local p = c
      for i = c + 1, n - 1 do if abs(a[i][c]) > abs(a[p][c]) then p = i end end
      a[c], a[p] = a[p], a[c]
      for i = c + 1, n - 1 do
        local f = a[i][c] / a[c][c]
        for j = c, n do a[i][j] = a[i][j] - f * a[c][j] end
      end
    end
    local x = {}
    for i = n - 1, 0, -1 do
      local v = a[i][n]
      for j = i + 1, n - 1 do v = v - a[i][j] * x[j] end
      x[i] = v / a[i][i]
      s = s + x[i]
    end
  end
  print(string.format("%.17g", s))
end
run()
