local cache,s={},0
for i=0,2999999 do local k=i%100 local v=cache[k] or -1
 if v<0 then v=k*k cache[k]=v end s=s+v end
print(s)
