local n=0 for r=1,3000 do local s='' for i=1,300 do s=s..string.char(97+i%26) end n=n+#s end print(n)
