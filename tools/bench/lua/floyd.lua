local n=150
local d={}
local seed=3
for i=0,n-1 do
  local row={}
  for j=0,n-1 do
    seed=(seed*75+74)%65537
    row[j] = (i==j) and 0 or (1 + seed%100)
  end
  d[i]=row
end
for k=0,n-1 do
  local dk=d[k]
  for i=0,n-1 do
    local di=d[i]
    local dik=di[k]
    for j=0,n-1 do
      local v=dik+dk[j]
      if v<di[j] then di[j]=v end
    end
  end
end
local s=0
for i=0,n-1 do for j=0,n-1 do s=s+d[i][j] end end
print(s)
