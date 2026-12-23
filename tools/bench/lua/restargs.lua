local function total(...) local s=0 local xs={...} for i=1,#xs do s=s+xs[i] end return s end
local s=0
for i=0,499999 do s=s+total(i%3,2,3,4) end
print(s)
