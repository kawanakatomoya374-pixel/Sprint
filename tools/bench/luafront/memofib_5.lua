local n=0 for r=1,3000 do local m={} local function fib(k) if k<2 then return k end local v=m[k] if v then return v end v=fib(k-1)+fib(k-2) m[k]=v return v end n=n+fib(60)%1000 end print(n)
