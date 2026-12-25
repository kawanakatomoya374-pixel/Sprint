local function iscallable(x) return type(x)=="function" end local function isarray(x) return type(x)=="table" and x[1]~=nil end
local function getiter(x) if isarray(x) then return ipairs elseif type(x)=="table" then return pairs end error("x") end
local function map(t,fn) local it=getiter(t) local r={} for k,v in it(t) do r[k]=fn(v) end return r end
local function filter(t,fn,keep) local it=getiter(t) local r={} if keep then for k,v in it(t) do if fn(v) then r[k]=v end end else for _,v in it(t) do if fn(v) then r[#r+1]=v end end end return r end
local function reduce(t,fn,first) local acc=first local st=first and true or false local it=getiter(t) for _,v in it(t) do if st then acc=fn(acc,v) else acc=v st=true end end return acc end
local function clamp(x,a,b) return x<a and a or (x>b and b or x) end local function round(x,i) if i then return round(x/i)*i end return x>=0 and math.floor(x+.5) or math.ceil(x-.5) end
local function find(t,v) local it=getiter(t) for k,x in it(t) do if x==v then return k end end end
local a={} for i=1,50 do a[i]=i*7%31 end local s=0 for r=1,4000 do s=s+reduce(filter(map(a,function(x) return x*2+r%2 end),function(x) return x%3==0 end),function(x,y) return x+y end,0)+(find(a,r%31) or 0)+clamp(r,10,500)+round(r*0.3) end print(s)
