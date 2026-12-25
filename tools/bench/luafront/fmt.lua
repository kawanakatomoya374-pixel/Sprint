local n=0 for i=1,1e6 do n=n+#string.format("%d:%5.2f:%s",i,i/3,"ab") end print(n)
