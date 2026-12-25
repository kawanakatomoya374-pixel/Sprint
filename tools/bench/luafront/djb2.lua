local w={} for i=1,500 do w[i]='key_'..i*7919 end local h=0 for r=1,200 do for i=1,#w do local s=w[i] local x=5381 for j=1,#s do x=(x*33+s:byte(j))%4294967296 end h=(h+x)%4294967296 end end print(h)
