local t={} for r=1,2000 do for i=1,1000 do t[i]={x=i,y=r,name="a"} end end print(t[5].y,#t)
