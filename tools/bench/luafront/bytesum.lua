local t=('hello world!'):rep(1000) local s=0 for r=1,40 do for i=1,#t do s=(s*31+t:byte(i))%65521 end end print(s)
