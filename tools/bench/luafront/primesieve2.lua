local n=0 for r=1,10 do local s={} for i=2,100000 do s[i]=true end for i=2,316 do if s[i] then for j=i*i,100000,i do s[j]=false end end end for i=2,100000 do if s[i] then n=n+1 end end end print(n)
