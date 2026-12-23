local function run()
  local a, b = {}, {}
  for i = 0, 999 do a[i + 1] = i % 17 b[i + 1] = i % 23 end
  local s = 0
  for r = 1, 300 do
    for i, v in ipairs(a) do s = s + (i - 1) % 3 * v end
    for i = 1, #a do s = s + a[i] * b[i] end
  end
  print(s)
end
run()
