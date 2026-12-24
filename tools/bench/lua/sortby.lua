local function run()
  local s = 0
  for r = 0, 19 do
    local a = {}
    for i = 0, 1999 do a[i + 1] = {id = i, score = (i * 7919 + r) % 1009} end
    table.sort(a, function(x, y) return x.score * 10000 + x.id < y.score * 10000 + y.id end)
    s = s + a[1].id + a[#a].id
  end
  print(s)
end
run()
