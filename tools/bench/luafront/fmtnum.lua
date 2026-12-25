local n=0 for i=1,200000 do n=n+#string.format("%05d %.2f %s",i,i/7,"ab") end print(n)
