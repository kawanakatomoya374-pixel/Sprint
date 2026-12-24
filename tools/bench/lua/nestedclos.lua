local function make(a) return function(b) return function(c) return a+b+c end end end
local s=0
for i=0,499999 do s=s+make(i%5)(2)(3) end
print(s)
