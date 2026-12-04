local seed=9
local a={}
for i=0,119999 do seed=(seed*75+74)%65537 a[i+1]={seed,i} end
table.sort(a,function(x,y) return x[1]<y[1] or (x[1]==y[1] and x[2]<y[2]) end)
local s=0
for i=1,#a,1000 do s=s+a[i][1]*7+a[i][2] end
print(s)
