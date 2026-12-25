local s=0 for i=1,300 do for j=i,300,2 do for k=1,10 do s=s+i*j%k end end end print(s)
