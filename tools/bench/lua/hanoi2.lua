local function move(p, n, a, b, c)
  if n == 0 then return 0 end
  local k = move(p, n - 1, a, c, b)
  local pa, pb = p[a], p[b]
  pb[#pb + 1] = pa[#pa]
  pa[#pa] = nil
  return k + 1 + move(p, n - 1, c, b, a)
end
local s = 0
for r = 1, 20 do
  local p = {{}, {}, {}}
  for i = 16, 1, -1 do p[1][17 - i] = i end
  s = s + move(p, 16, 1, 2, 3) + #p[2]
end
print(s)
