local seed, text = 11, {}
for i = 1, 4000000 do seed = (seed * 16807) % 2147483647; text[i] = 97 + seed % 3 end
local total = 0
for _, pat in ipairs({"abc", "aabaa", "cabcab", "bbbb", "acbacbacb"}) do
  local p, m = {}, #pat
  for i = 1, m do p[i] = pat:byte(i) end
  local fail = {}
  for i = 1, m do fail[i] = 0 end
  local k = 0
  for i = 2, m do
    while k > 0 and p[i] ~= p[k + 1] do k = fail[k] end
    if p[i] == p[k + 1] then k = k + 1 end
    fail[i] = k
  end
  local q = 0
  for j = 1, #text do
    local c = text[j]
    while q > 0 and c ~= p[q + 1] do q = fail[q] end
    if c == p[q + 1] then q = q + 1 end
    if q == m then total = total + 1; q = fail[q] end
  end
end
print(total)
