local n=500000
local a={}
local seed=11
for i=1,n do seed=(seed*75+74)%65537 a[i]=seed/65537.0 end
local lo,hi,sum=2.0,-1.0,0.0
for r=1,12 do
  for i=1,n do
    local x=a[i]
    if x<lo then lo=x end
    if x>hi then hi=x end
    sum=sum+x
  end
end
print(math.floor(lo*1000000),math.floor(hi*1000000),math.floor(sum))
