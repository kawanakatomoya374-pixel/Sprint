local n=0 local function risky(x) if x%50==0 then error('bad') end return x end for i=1,300000 do local ok,v=pcall(risky,i) if ok then n=n+v%3 else n=n-1 end end print(n)
