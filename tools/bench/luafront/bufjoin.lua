local n=0 for r=1,60 do local b={} for i=1,2000 do b[#b+1]=i b[#b+1]=',' end n=n+#table.concat(b) end print(n)
