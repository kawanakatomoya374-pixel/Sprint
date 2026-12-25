local vals={1,2.5,3,"4",5.25,-0.0,7,2^53,9} local r={}
for op=1,4 do local s=0 for i=1,20000 do local a,b=vals[i%9+1],vals[(i*7)%9+1]
 if b~=0 then if op==1 then s=s+a+b elseif op==2 then s=s+(a-b) elseif op==3 then s=s+a*b%1000 else s=s+a/b end end if a~="4" and b~="4" then if a<b then s=s+1 elseif a>=b then s=s-0.5 end end end r[op]=string.format("%.10g",s) end
print(table.concat(r," "))
