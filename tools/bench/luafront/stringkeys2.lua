local t={} for i=1,200 do t["k"..i]=i end local s=0 for r=1,3000 do for k,v in pairs(t) do s=s+v end end for r=1,500 do for i=1,200 do s=s+t["k"..i] end end print(s)
