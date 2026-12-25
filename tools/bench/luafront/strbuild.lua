local n=0 for r=1,200 do local t={} for i=1,1000 do t[#t+1]="item"..i t[#t+1]="=" t[#t+1]=i*2 t[#t+1]=";" end n=n+#table.concat(t) end print(n)
