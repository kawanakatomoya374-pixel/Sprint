local function gcd(a,b) while b ~= 0 do a, b = b, a % b end return a end
local s = 0
for i=1,1499 do for j=1,1499 do s = s + gcd(i,j) end end
print(s)
