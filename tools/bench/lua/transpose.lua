local function run()
  local n, m = 100, {}
  for i = 0, n - 1 do
    m[i + 1] = {}
    for j = 0, n - 1 do m[i + 1][j + 1] = (i * j) % 13 end
  end
  local s = 0
  for r = 0, 499 do
    local t = {}
    for j = 1, n do
      local row = {}
      for i = 1, n do row[i] = m[i][j] end
      t[j] = row
    end
    for i = 0, n - 1 do s = s + t[i + 1][(r + i) % n + 1] end
    m = t
  end
  print(s)
end
run()
