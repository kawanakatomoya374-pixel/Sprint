local function bt(d) if d==0 then return {} end return {bt(d-1),bt(d-1)} end local function chk(t) if t[1] then return 1+chk(t[1])+chk(t[2]) end return 1 end
local N=14 local long=bt(N) for d=4,N,4 do local it=2^(N-d+4) local c=0 for i=1,it do c=c+chk(bt(d)) end print(it,d,c) end print(chk(long))
