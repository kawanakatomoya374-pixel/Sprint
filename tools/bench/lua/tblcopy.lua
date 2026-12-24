local function run()
  local base, s = {a = 1, b = 2, c = 3, d = 4, e = 5}, 0
  for i = 0, 199999 do
    local t = {}
    for k, v in pairs(base) do t[k] = v end
    t.b = i
    for k, v in pairs({f = i % 5, c = 9}) do t[k] = v end
    local n = 0
    for _ in pairs(t) do n = n + 1 end
    s = s + t.b % 7 + t.f + t.c + n
  end
  print(s)
end
run()
