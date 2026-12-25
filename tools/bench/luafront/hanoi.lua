local n=0 local function h(d,a,b,c) if d==0 then return end h(d-1,a,c,b) n=n+1 h(d-1,c,b,a) end h(20,1,2,3) print(n)
