local cache=setmetatable({},{__index=function(t,k) local v={id=k,sq=k*k} rawset(t,k,v) return v end}) local s=0 for i=1,1500000 do s=s+cache[i%500].sq%7 end print(s)
