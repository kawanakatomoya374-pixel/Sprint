local function ways(m,a,b)
 if a==0 or b==0 then return 1 end
 local k=a..","..b
 local v=m[k]
 if v then return v end
 local r=(ways(m,a-1,b)+ways(m,a,b-1))%1000003
 m[k]=r return r
end
local s=0
for i=0,19 do s=s+ways({},80,80+i) end
print(s)
