local m = 1000003
local bits = {}
for i = 0, m - 1 do bits[i] = false end
for i = 0, 99999 do
  local k = i * 7 + 1
  bits[(k * 31) % m] = true; bits[(k * 131 + 7) % m] = true; bits[(k * 1009 + 13) % m] = true
end
local positive = 0
for rep = 1, 60 do
  for k = 0, 199999 do
    if bits[(k * 31) % m] and bits[(k * 131 + 7) % m] and bits[(k * 1009 + 13) % m] then positive = positive + 1 end
  end
end
print(positive)
