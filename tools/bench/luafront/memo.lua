local c=setmetatable({},{__index=function(t,k) local v=k*k rawset(t,k,v) return v end}) local s=0 for r=1,20 do for i=1,200000 do s=s+c[i] end end print(s)
