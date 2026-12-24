local a={} for i=0,199 do a[i+1]=i end
local function any(t,f) for i=1,#t do if f(t[i]) then return true end end return false end
local function all(t,f) for i=1,#t do if not f(t[i]) then return false end end return true end
local function reduce(t,f,v) for i=1,#t do v=f(v,t[i]) end return v end
local n=0
for r=0,2999 do
 if any(a,function(x) return x>150+r%10 end) then n=n+1 end
 if all(a,function(x) return x>=0 end) then n=n+1 end
 n=n+reduce(a,function(p,x) return p+x end,0)%7
end
print(n)
