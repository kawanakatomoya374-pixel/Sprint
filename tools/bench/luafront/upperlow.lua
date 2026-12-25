local n=0 for i=1,200000 do local s=("Name%d"):format(i%100) if s:upper()==s:lower():upper() then n=n+#s end end print(n)
