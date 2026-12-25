local t={} for i=1,300000 do t[#t%64+1]=string.char(65+i%26) end print(table.concat(t))
