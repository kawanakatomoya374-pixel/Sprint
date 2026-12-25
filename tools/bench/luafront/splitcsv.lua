local line='12,abc,3.5,hello world,,x,99' local n=0 for i=1,40000 do local t={} for f in (line..','):gmatch('([^,]*),') do t[#t+1]=f end n=n+#t+#t[4] end print(n)
