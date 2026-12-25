local n=0 for i=1,300000 do local s=tostring(i) if s==s:reverse() then n=n+1 end end print(n)
