local function run()
  local t, s, n = {}, 0, 0
  for i = 0, 1499999 do
    t[i] = i * 2
    n = n + 1
    if i >= 100 then
      s = s + t[i - 100]
      t[i - 100] = nil
      n = n - 1
    end
  end
  print(string.format("%.0f", s), n)
end
run()
