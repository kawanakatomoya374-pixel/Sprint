local s=0 for i=1,200000 do local t='HP: '..(i%100)..'/'..100 ..'  Score: '..i*10 s=s+#t end print(s)
