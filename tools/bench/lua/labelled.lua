local s=0
for r=0,2999 do for i=0,49 do for j=0,49 do if j>i then break end s=s+j end end end
print(s)
