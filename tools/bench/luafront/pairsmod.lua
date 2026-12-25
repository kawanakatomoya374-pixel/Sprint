local t={} for i=1,200 do t["k"..i]=i end local n=0 for r=1,3000 do for k,v in pairs(t) do t[k]=v+1 n=n+v end end print(n)
