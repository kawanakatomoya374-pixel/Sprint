local n=0 for r=1,100 do local t={} for i=1,2000 do table.insert(t,{id=i,n="a"}) end for i=#t,1,-1 do if t[i].id%2==0 then table.remove(t,i) end end n=n+#t end print(n)
