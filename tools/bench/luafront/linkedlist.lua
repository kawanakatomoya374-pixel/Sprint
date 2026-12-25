local s=0 for r=1,20 do local h for i=1,50000 do h={v=i,n=h} end local p=h while p do s=s+p.v p=p.n end end print(s)
