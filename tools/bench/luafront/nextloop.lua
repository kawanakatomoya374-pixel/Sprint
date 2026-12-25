local t={} for i=1,100 do t[i]=i end for i=1,100 do t["a"..i]=i end local n=0 for r=1,5000 do local k,v=next(t) while k do n=n+v k,v=next(t,k) end end print(n)
