local function mul(a,b) local r={} for i=0,3 do for j=1,4 do r[i*4+j]=0.5 end end return r end
local r for i=1,150000 do r=mul(1,2) end print(r[1],r[4])
