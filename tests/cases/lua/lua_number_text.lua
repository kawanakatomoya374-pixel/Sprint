-- numbers as text: %d, %.nf and tostring against LuaJIT
local seed=42
local function rnd() seed=(seed*16807)%2147483647 return seed/2147483647 end
local function int(a,b) return a+math.floor(rnd()*(b-a+1)) end
local h=0
local function add(s) for i=1,#s do h=(h*31+s:byte(i))%1000000007 end end
local fm={"%.2f","%5.1f","%-8.3f|","%08.2f","%+.0f","% .4f","%f","%.9f","%d","%5d","%-6d|","%06d","%+d","% d","%.17f","%.15f","%3.14f","%.1f","%0+9.2f","%-09.2f|"}
for i=1,60000 do
  local m=rnd()+rnd()*2^-31
  local e=int(-12,14)
  local x=(int(0,1)==0 and -1 or 1)*m*10^e
  if i%5==0 then x=int(-100000,100000)/8 elseif i%7==0 then x=int(-1000000,1000000)/1000 elseif i%11==0 then x=int(1,9)*10^int(-5,13) end
  local s=string.format(fm[i%#fm+1],x)
  add(s) add(tostring(x)) add(x.."")
  if i%6000<2 then print(s,x,h) end
end
print(h, string.format("%d %5.1f %s %05d",-0.0,-0.04,"x",-42),0.1,0.01,0.001,0.0001,0.3,0.7,1234567890123.25,-1.5,1/3,2/3,1e13+0.5,99999999999999.9,0.99999999999999999,0.999999999999995,0.99999999999999506)
