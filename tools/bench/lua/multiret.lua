local floor=math.floor
local function divmod(a,b) return floor(a/b), a%b end
local s=0
for i=0,1999999 do local q,r=divmod(i,7) s=s+q+r end
print(s)
