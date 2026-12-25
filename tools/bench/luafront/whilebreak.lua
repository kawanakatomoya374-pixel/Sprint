local n=0 for i=1,200000 do local x=i local k=0 while true do if x==1 then break end if x%2==0 then x=x/2 else x=3*x+1 end k=k+1 if k>30 then break end end n=n+k end print(n)
