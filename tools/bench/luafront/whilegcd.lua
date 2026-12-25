local s=0 for i=1,300000 do local a,b=i,i*7%1000+1 while b~=0 do a,b=b,a%b end s=s+a end print(s)
