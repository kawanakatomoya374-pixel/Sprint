-- calls as deep as LuaJIT takes them; too deep is an error like any other
local function d(n) if n==0 then return 0 end return 1+d(n-1) end
for _,n in ipairs{1000,5000,20000} do print(n,pcall(d,n)) end
print((pcall(d,1000000)))
local function inf() return 1+inf() end
local ok,e=pcall(inf) print(ok,(e:gsub('^.-:%d+: ','')))
local function deep(n,a) if n==0 then coroutine.yield('deep') return 0 end local ok,v=true,nil
  if n%100==0 then ok,v=pcall(deep,n-1,a) else v=deep(n-1,a) end assert(ok) return 1+v+#a-1 end
for _,n in ipairs{10,100,600,3000,10000} do
  local c=coroutine.wrap(deep) print(n,pcall(c,n,{n})) collectgarbage() print(c())
end
print(coroutine.resume(coroutine.create(function() return (pcall(inf)) end)))
local function p(n) if n==0 then return 'ok' end local a,b=pcall(p,n-1) return b end
for _,n in ipairs{100,1000,5000} do print(n,p(n)) end
local function g(n) if n==0 then return 'x' end return (('a'):gsub('a',function() return g(n-1) end)) end
for _,n in ipairs{20,60,150} do print(n,pcall(g,n)) end
local mt={} mt.__index=function(t,k) if k==0 then return 0 end return t[k-1] end local t=setmetatable({},mt)
for _,n in ipairs{20,60,150} do print(n,pcall(function() return t[n] end)) end
