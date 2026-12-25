local a,b,c=1,2,3 for i=1,5000000 do a,b,c=b,c,(a+i)%1000 end print(a,b,c)
