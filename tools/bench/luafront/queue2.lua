local q={} local head,tail=1,0 local s=0 for i=1,300 do tail=tail+1 q[tail]=i end for i=1,3e6 do tail=tail+1 q[tail]=i local v=q[head] q[head]=nil head=head+1 s=s+v end print(tail-head,s)
