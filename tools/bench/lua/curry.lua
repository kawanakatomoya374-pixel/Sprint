local function add(a) return function(b) return a + b end end
local s = 0
for i = 0, 4999999 do s = s + add(i)(3) % 7 end
print(s)
