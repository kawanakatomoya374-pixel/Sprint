local w={}
for i=0,999 do w[i+1]="w"..((i*7919)%1000) end
local n=0
for r=1,200 do for i=1,999 do if w[i]<w[i+1] then n=n+1 end if w[i]==w[1] then n=n+1 end end end
print(n)
