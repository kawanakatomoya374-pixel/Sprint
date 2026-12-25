local n=0 for r=1,2000 do local t={} for i=1,50 do t[i]=i*r end n=n+#table.concat(t,",") end print(n)
