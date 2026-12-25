local s=0 for i=1,150000 do local t=string.format('%02d:%02d.%03d',math.floor(i/3600)%60,math.floor(i/60)%60,i%1000) s=s+#t+t:byte(5) end print(s)
