local t={} for i=1,1000 do t[i]=tostring(i*1.25) end local s=0 for r=1,300 do for i=1,1000 do s=s+tonumber(t[i]) end end print(s)
