local s=0
for i=0,19999 do local j=0
 while true do j=j+1
  if j%3~=0 then if j>200 then break end s=s+j end
 end
end
print(s)
