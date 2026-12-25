local a,b,c=0,1,0 for i=1,30000000 do c=a+b a=b b=c%1000007 end print(a,b)
