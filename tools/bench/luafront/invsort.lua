local t={} local n=0 for r=1,40 do for i=1,300 do t[i]=(i*7919*r)%1009 end for i=2,300 do local v=t[i] local j=i-1 while j>0 and t[j]>v do t[j+1]=t[j] j=j-1 end t[j+1]=v end n=n+t[150] end print(n)
