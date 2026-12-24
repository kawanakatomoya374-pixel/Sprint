local function perms(items)
  local n = #items
  if n <= 1 then return {items} end
  local out = {}
  for i = 1, n do
    local rest = {}
    for j = 1, n do if j ~= i then rest[#rest + 1] = items[j] end end
    local ps = perms(rest)
    for k = 1, #ps do
      local p, q = ps[k], {items[i]}
      for j = 1, #p do q[j + 1] = p[j] end
      out[#out + 1] = q
    end
  end
  return out
end
local s = 0
for r = 1, 12 do
  local ps = perms({1, 2, 3, 4, 5, 6, 7})
  for i = 1, #ps do s = s + ps[i][1] * ps[i][7] end
end
print(s)
