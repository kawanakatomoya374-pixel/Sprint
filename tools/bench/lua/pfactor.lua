local total=0
for n=2,59999 do
  local m,p=n,2
  while p*p<=m do
    while m%p==0 do total=total+1 m=math.floor(m/p) end
    p=p+1
  end
  if m>1 then total=total+1 end
end
print(total)
