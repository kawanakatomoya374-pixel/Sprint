local function run()
  local base = {}
  for i = 0, 63 do base[i + 1] = (i * 31) % 97 end
  local s = 0
  for r = 0, 59999 do
    local a, n = {}, #base
    for i = 1, n do a[i] = base[i] end
    for i = 1, math.floor(n / 2) do a[i], a[n - i + 1] = a[n - i + 1], a[i] end
    a[n + 1] = r
    local at = -1
    for i = 1, n + 1 do if a[i] == r % 97 then at = i - 1 break end end
    s = s + at + a[1]
    for i = 1, n + 1 do if a[i] == 200 then s = s + 1 break end end
  end
  print(s)
end
run()
