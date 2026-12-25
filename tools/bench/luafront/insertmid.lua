local s=0 for r=1,300 do local t={} for i=1,200 do table.insert(t,math.floor(#t/2)+1,i) end s=s+t[100] end print(s)
