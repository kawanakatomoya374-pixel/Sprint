local s=0 for r=1,40 do local t={} for i=1,50000 do t["k"..(i%5000)]=i end for k,v in pairs(t) do s=s+v end end print(s)
