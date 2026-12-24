local s = 0
for i = 0, 399999 do
  local t = tostring(i * 7)
  s = s + tonumber(t) % 1000
end
local f = 0
for i = 0, 199999 do f = f + tonumber(tostring(i) .. ".5") end
print(s, string.format("%.1f", f))
