local bxor,lshift,rshift=bit.bxor,bit.lshift,bit.rshift local x,s=123456789,0 for i=1,10000000 do x=bxor(x,lshift(x,13)) x=bxor(x,rshift(x,17)) x=bxor(x,lshift(x,5)) s=s+bit.band(x,255) end print(s)
