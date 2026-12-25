local bit=require('bit') local bxor,ls,rs=bit.bxor,bit.lshift,bit.rshift local x=123456789 local s=0 for i=1,5000000 do x=bxor(x,ls(x,13)) x=bxor(x,rs(x,17)) x=bxor(x,ls(x,5)) s=s+x%7 end print(s)
