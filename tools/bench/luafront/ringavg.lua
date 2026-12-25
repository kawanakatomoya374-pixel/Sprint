local N=32 local b,i,s={},0,0 for k=1,N do b[k]=0 end local t=0 for f=1,3000000 do i=i%N+1 local v=f%17 s=s-b[i]+v b[i]=v t=t+s/N end print(t)
