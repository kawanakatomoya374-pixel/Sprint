io.stdout:setvbuf("no")
function love.errorhandler(m) print("ERR",m,debug.traceback()) return function() return 1 end end
local function show(v,d) if type(v)=="table" and (d or 0)<3 then local k={} for i in pairs(v) do k[#k+1]=i end table.sort(k,function(a,b) return tostring(a)<tostring(b) end) local o={} for _,i in ipairs(k) do o[#o+1]=tostring(i).."="..show(v[i],(d or 0)+1) end return "{"..table.concat(o,",").."}" end return (tostring(v):gsub("0x%x+","ADDR")) end
function try(n,f,...) local r={pcall(f,...)} local c=select("#",...) local o={} for i=1,math.max(#r,table.maxn(r)) do o[i]=show(r[i]) end print(n,unpack(o)) end
