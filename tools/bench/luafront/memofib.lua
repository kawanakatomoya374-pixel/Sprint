local n=0 for r=1,3000 do local m={} local function f(n) if n<2 then return n end local v=m[n] if v then return v end v=f(n-1)+f(n-2) m[n]=v return v end n=n+f(60)%1000 end print(n)
