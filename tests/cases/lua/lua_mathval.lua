local M={} for k,v in pairs(math) do M[k]=v end
local nan,inf=0/0,1/0
local vals={0,1,-1,2.5,-2.5,1e300,inf,-inf,nan,7,3}
for _,n in ipairs{"abs","sqrt","sin","cos","tan","exp","atan","floor","ceil"} do
  local s={} for r=1,40 do for i,v in ipairs(vals) do local x=M[n](v) if r==40 then s[i]=x==x and string.format("%.10g",x) or "nan" end end end print(n,table.concat(s," "))
end
for _,n in ipairs{"max","min","atan2","pow","fmod"} do
  for i,a in ipairs(vals) do local s={} for r=1,60 do for j,b in ipairs(vals) do local x=M[n](a,b) if r==60 then s[j]=x==x and string.format("%.10g",x) or "nan" end end end print(n,table.concat(s," ")) end
end
local t={"max","min","max"} local c=0 for i=1,3000 do c=c+M[t[i%3+1]](i%7,i%5,i%11+0.5) end print(c)
c=0 for i=1,3000 do local f=M[t[i%3+1]] c=c+f(i%7,i%5) end print(c)
print((pcall(function() local x=0 for i=1,300 do x=M[t[i%3+1]](x,i<290 and i or {}) end end)))
