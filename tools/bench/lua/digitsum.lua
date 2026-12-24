local floor = math.floor
local function dsum(n) local s = 0; while n > 0 do s = s + n % 10; n = floor(n / 10) end return s end
local function happy(n)
  while n ~= 1 and n ~= 4 do
    local s = 0
    while n > 0 do local d = n % 10; s = s + d * d; n = floor(n / 10) end
    n = s
  end
  return n == 1
end
local a, b = 0, 0
for i = 1, 299999 do
  if i % dsum(i) == 0 then a = a + 1 end
  if happy(i) then b = b + 1 end
end
print(a, b)
