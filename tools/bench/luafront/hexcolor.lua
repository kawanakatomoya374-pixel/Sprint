local n=0 for i=1,100000 do local c=string.format('#%02x%02x%02x',i%256,(i*7)%256,(i*13)%256) local r,g,b=c:match('#(%x%x)(%x%x)(%x%x)') n=n+tonumber(r,16)+tonumber(g,16)+tonumber(b,16) end print(n)
