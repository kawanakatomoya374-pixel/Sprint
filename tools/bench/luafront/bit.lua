local band,bxor,lshift,rshift=bit.band,bit.bxor,bit.lshift,bit.rshift local x=1 for i=1,3e7 do x=bxor(x,lshift(x,13)) x=bxor(x,rshift(x,17)) x=bxor(x,lshift(x,5)) end print(x)
