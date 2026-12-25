local q={} local head,tail=1,0 for i=1,1e7 do tail=tail+1 q[tail]=i if i%2==0 then q[head]=nil head=head+1 end end print(tail-head)
