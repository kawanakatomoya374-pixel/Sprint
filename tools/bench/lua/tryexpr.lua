local function half(i) if i%100==0 then error("x") end return i%9 end
local s=0
for i=0,499999 do local ok,v=pcall(half,i) s=s+(ok and v or 100) end
print(s)
