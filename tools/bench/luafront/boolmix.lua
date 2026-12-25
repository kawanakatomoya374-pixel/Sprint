local s=0 for i=1,3000000 do local a,b,c=i%2==0,i%3==0,i%5==0 if (a and b) or (not a and c) then s=s+1 end local x=a and 1 or b and 2 or 3 s=s+x end print(s)
