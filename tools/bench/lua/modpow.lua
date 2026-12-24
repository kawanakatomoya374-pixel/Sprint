local function modpow(b, e, m)
  local r = 1
  while e > 0 do
    if e % 2 == 1 then r = r * b % m end
    b = b * b % m
    e = math.floor(e / 2)
  end
  return r
end
local s = 0
for i = 1, 1499999 do s = (s + modpow(i, 65537, 1000003)) % 1000003 end
print(s)
