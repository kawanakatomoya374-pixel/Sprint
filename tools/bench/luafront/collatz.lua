local best,bi=0,0 for i=1,120000 do local n,c=i,0 while n~=1 do if n%2==0 then n=n/2 else n=3*n+1 end c=c+1 end if c>best then best,bi=c,i end end print(best,bi)
