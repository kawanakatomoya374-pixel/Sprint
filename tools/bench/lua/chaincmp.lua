local c=0
for i=0,9999999 do local v=i%1000 if 100<v and v<=700 then c=c+1 end end
print(c)
