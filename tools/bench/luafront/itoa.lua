local n=0 for i=1,300000 do local s=tostring(i) n=n+#s+s:byte(1) end print(n)
