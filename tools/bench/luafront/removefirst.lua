local t={} for i=1,200 do t[i]=i end local s=0 for i=1,200000 do local v=table.remove(t,1) s=s+v table.insert(t,v+1) end print(s)
