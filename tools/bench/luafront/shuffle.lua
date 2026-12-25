local t={} for i=1,1000 do t[i]=i end local s=1 for r=1,400 do for i=#t,2,-1 do s=(s*16807)%2147483647 local j=s%i+1 t[i],t[j]=t[j],t[i] end end print(t[1],t[500],t[1000])
