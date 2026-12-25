local d={h=1,t=0} local s=0 for i=1,1000000 do d.t=d.t+1 d[d.t]=i if d.t-d.h>50 then local v=d[d.h] d[d.h]=nil d.h=d.h+1 s=s+v end end print(s)
