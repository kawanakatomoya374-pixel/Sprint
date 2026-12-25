local ins=table.insert local n=0 for r=1,200 do local t={} for i=1,2000 do ins(t,i) end n=n+#t end print(n)
