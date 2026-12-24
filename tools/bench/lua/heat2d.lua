local function run()
  local n, a, b = 100, {}, {}
  for i = 1, n do a[i] = {}; b[i] = {}; for j = 1, n do a[i][j] = 0.0; b[i][j] = 0.0 end end
  for i = 1, n do a[1][i] = 100.0; b[1][i] = 100.0 end
  for t = 1, 2500 do
    for i = 2, n - 1 do
      local up, mid, dn, out = a[i - 1], a[i], a[i + 1], b[i]
      for j = 2, n - 1 do out[j] = mid[j] + 0.2 * (up[j] + dn[j] + mid[j - 1] + mid[j + 1] - 4.0 * mid[j]) end
    end
    a, b = b, a
  end
  local s = 0
  for i = 1, n do for j = 1, n do s = s + a[i][j] end end
  print(string.format("%.17g", s))
end
run()
