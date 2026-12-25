local u=unpack local s=0 local t={1,2,3} for i=1,1000000 do local a,b,c=u(t) s=s+a+b+c end print(s)
