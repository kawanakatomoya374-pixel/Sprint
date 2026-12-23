local n=30
local g={}
for i=0,n-1 do g[i]={} for j=0,n-1 do g[i][j]={} for k=0,n-1 do g[i][j][k]=i+j+k end end end
local s=0
for r=1,20 do for i=0,n-1 do for j=0,n-1 do for k=0,n-1 do s=s+g[i][j][k] end end end end
print(s)
