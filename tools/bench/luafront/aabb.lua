local function hit(a,b) return a.x<b.x+b.w and b.x<a.x+a.w and a.y<b.y+b.h and b.y<a.y+a.h end local r={} for i=1,300 do r[i]={x=(i*37)%500,y=(i*91)%400,w=20,h=20} end
local n=0 for f=1,150 do for i=1,#r do for j=i+1,#r do if hit(r[i],r[j]) then n=n+1 end end end end print(n)
