local function chk(t,lo,hi) local n,s=0,0 for k,v in pairs(t) do n=n+1 s=s+k*v end local r=0 for i=lo,hi do r=r+(t[i] or -1) end return n,s,r,#t end
for _,n in ipairs{3,8,9,20,300,5000} do
  local t={} for i=1,n do t[i]=i*2 end t[0]=7 print(chk(t,0,n)) t[n+1]=5 t[-1]=3 print(chk(t,-1,n+1))
  local b={} for i=n,1,-1 do b[i]=i end print(chk(b,1,n)) b[0]=1 for i=1,50 do b[#b+1]=i end print(chk(b,0,n+50))
  while #b>2 do b[#b]=nil end print(chk(b,0,3))
  local q={} for i=n,0,-1 do q[i]=i q[i+n+1]=i end print(chk(q,0,n)) q[0]=nil q[0]=9 q[0]=nil q[1]=nil q[1]=4 q[0]=6 print(chk(q,0,n)) q.x=nil q["1"]=2 q["1"]=nil print(chk(q,0,n))
end
local s=0 for r=1,200 do local t={} for i=100,1,-1 do t[i]={i} end for i=1,100 do s=s+t[i][1] end end print(s)
