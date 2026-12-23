local n = 2001
local a = {}
for i = 0, n - 1 do a[i] = 0 end
a[math.floor(n / 2)] = 1
local count = 0
for gen = 1, 8000 do
  local b = {}
  for i = 0, n - 1 do b[i] = 0 end
  for i = 1, n - 2 do
    local l, c, r = a[i - 1], a[i], a[i + 1]
    if l == 1 then
      if c == 0 and r == 0 then b[i] = 1 end
    elseif c == 1 or r == 1 then b[i] = 1 end
  end
  a = b
  count = count + a[math.floor(n / 2)]
end
print(count)
