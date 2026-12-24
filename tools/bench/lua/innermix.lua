local bit=require"bit"
local function run()
 local dx={1,0,-1,0} local s=0
 for i=0,2999999 do
  for q=1,#dx do local d=dx[q] s=s+d*i end
  for k=0,2 do s=s+k end
  for k=bit.band(i,3),3 do s=bit.bxor(s,k) end
 end
 print(s) end run()
