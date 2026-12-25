-- a compiled loop stores new tables under names of old ones; the collector must see them
local old={x=false,n=0}
local pad={} for i=1,200000 do pad[i]={i} end
collectgarbage()
local bad=0
local function mk(r) for i=1,300 do old.x={v=i,w=r} end end
local function junk() local j={} for k=1,60000 do j[k]={v=-1,w=-1} end return #j end
for r=1,60 do
  junk() mk(r) junk()
  if old.x.v~=300 or old.x.w~=r then bad=bad+1 end
end

for i=1,500 do old.y=old end   -- the table itself is the value
print(bad,old.y==old,old.x.v)
