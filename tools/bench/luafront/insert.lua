local n=0 for r=1,200 do local t={} for i=1,10000 do table.insert(t,i) end while #t>0 do n=n+table.remove(t) end end print(n)
