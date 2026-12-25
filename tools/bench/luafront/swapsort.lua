local s=0 for r=1,60 do local t={} for i=1,200 do t[i]=(i*7919)%1009 end for i=1,#t do for j=1,#t-i do if t[j]>t[j+1] then t[j],t[j+1]=t[j+1],t[j] end end end s=s+t[1]+t[200] end print(s)
