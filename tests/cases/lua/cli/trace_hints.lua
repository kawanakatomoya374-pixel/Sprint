local O={} O.__index=O function O:push(v) self.n=self.n+1 self[self.n]=v end 
local a,b,c,o={n=0},{n=3,4,5,6},{n=0,x=1,y=2},setmetatable({n=0},O) local s=0 local j=1
for i=1,400 do b.n=b.n+1 b[b.n]=i end
for i=1,80 do for j=1,7 do if b.n<60 then table.sort(b) end s=(s+(a[i%(a.n+1)] or 1))%1000003 end o:push(i%5+1) if i%36==0 then o=setmetatable({n=0},O) end end
for _,t in ipairs({a,b,c,o}) do local q,e=0,0 print(t.n,q,e,t[1],t[2],t[t.n],t.x,t.z1) end
