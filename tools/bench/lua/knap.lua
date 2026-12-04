local n,cap=200,5000
local w,v={},{}
local seed=5
for i=1,n do
  seed=(seed*75+74)%65537 w[i]=1+seed%90
  seed=(seed*75+74)%65537 v[i]=1+seed%500
end
local dp={}
for c=0,cap do dp[c]=0 end
for r=1,4 do
  for i=1,n do
    local wi,vi=w[i],v[i]
    local c=cap
    while c>=wi do
      local x=dp[c-wi]+vi
      if x>dp[c] then dp[c]=x end
      c=c-1
    end
  end
end
print(dp[cap])
