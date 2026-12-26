-- a record made anew every turn, whose writes into a table go the long way (the checks in front of the loop are made again)
local V={} V.__index=V
local function mk(p,q) return setmetatable({p=p,q=q},V) end
local function go(n)
  local pool,map={},{}
  for i=1,20 do pool[i]={v=i} end
  local vb,x=mk(3,4),1
  for i=1,n do
    vb=mk((pool[i%20+1].v*3+i)%1000,62)
    map[x%200]=i
    x=(x*1103+12345)%65536
  end
  return vb.p,vb.q
end
for _,n in ipairs{1,40,60,61,62,63,64,65,100,900,1500} do print(n,go(n)) end
-- a queue: written at its end, cleared at its front; small, long, emptied, refilled
local function queue(n,k,s)
  local q,h,t,x={},s,s-1,0
  for i=1,n do t=t+1 q[t]=i*2 if i%k==0 then x=x+(q[h] or 0) q[h]=nil h=h+1 end end
  local c=0 for i=h,t do c=c+q[i] end
  while h<=t do q[h]=nil h=h+1 end
  local e=next(q)==nil
  for i=1,50 do t=t+1 q[t]='s'..i if i%3==0 then q[t-1]=nil end end
  local m=0 for _ in pairs(q) do m=m+1 end
  return x,c,tostring(e),m
end
for _,k in ipairs{1,2,3,7} do for _,s in ipairs{1,0,-5,99,2000} do print(k,s,queue(3000,k,s)) end end
