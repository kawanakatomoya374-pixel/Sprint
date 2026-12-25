local n=0 for i=1,60000 do local h=string.format("#%02x%02x%02x",i%256,(i*3)%256,(i*7)%256) local r,g,b=h:match("#(%x%x)(%x%x)(%x%x)") n=n+tonumber(r,16)+tonumber(g,16)+tonumber(b,16) end print(n)
