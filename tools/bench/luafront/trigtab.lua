local sin,cos,atan2,abs=math.sin,math.cos,math.atan2,math.abs local s=0 for i=1,600000 do local a=i*0.01 s=s+abs(sin(a))+cos(a)*0.5+atan2(i%7-3,2) end print(string.format("%.4f",s))
