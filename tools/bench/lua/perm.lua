local cnt=0
local a={[0]=0,1,2,3,4,5,6,7,8}
local function perm(k)
  if k==9 then if a[0]<a[8] then cnt=cnt+1 end return end
  for i=k,8 do
    a[k],a[i]=a[i],a[k]
    perm(k+1)
    a[k],a[i]=a[i],a[k]
  end
end
perm(0)
print(cnt)
