local n=0 for i=1,200000 do local s=('abc'..i):reverse():upper() if s:sub(1,1)=='7' then n=n+#s end end print(n)
