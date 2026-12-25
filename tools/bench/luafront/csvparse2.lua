local line='12,abc,3.5,hello world,,7' local n=0 for i=1,50000 do local f={} for v in (line..','):gmatch('([^,]*),') do f[#f+1]=v end n=n+#f+(tonumber(f[1]) or 0) end print(n)
