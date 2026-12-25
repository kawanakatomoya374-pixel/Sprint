local t={} for i=1,1000 do t[i]=i end for r=1,10000 do for i=2,999 do t[i]=t[i-1]+t[i+1]-t[i] end end print(t[500])
