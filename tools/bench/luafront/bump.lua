local abs,floor,ceil,min,max=math.abs,math.floor,math.ceil,math.min,math.max
local cs=64 local rows={} local rects={}
local function toCell(x,y) return floor(x/cs)+1,floor(y/cs)+1 end
local function cellRect(x,y,w,h) local cx,cy=toCell(x,y) local cr,cb=ceil((x+w)/cs),ceil((y+h)/cs) return cx,cy,cr-cx+1,cb-cy+1 end
local function add(it,x,y,w,h) rects[it]={x=x,y=y,w=w,h=h} local cl,ct,cw,ch=cellRect(x,y,w,h) for cy=ct,ct+ch-1 do rows[cy]=rows[cy] or {} local r=rows[cy] for cx=cl,cl+cw-1 do r[cx]=r[cx] or {n=0,items={}} local c=r[cx] c.items[it]=true c.n=c.n+1 end end end
local function rem(it) local r0=rects[it] rects[it]=nil local cl,ct,cw,ch=cellRect(r0.x,r0.y,r0.w,r0.h) for cy=ct,ct+ch-1 do local r=rows[cy] for cx=cl,cl+cw-1 do local c=r[cx] c.items[it]=nil c.n=c.n-1 end end end
local function query(x,y,w,h) local cl,ct,cw,ch=cellRect(x,y,w,h) local n=0 local vis={} for cy=ct,ct+ch-1 do local r=rows[cy] if r then for cx=cl,cl+cw-1 do local c=r[cx] if c and c.n>0 then for it in pairs(c.items) do if not vis[it] then vis[it]=true local o=rects[it] if o.x<x+w and x<o.x+o.w and o.y<y+h and y<o.y+o.h then n=n+1 end end end end end end end return n end
local its={} for i=1,200 do its[i]={id=i} add(its[i],(i*97)%1000,(i*61)%700,16+i%20,16) end
local s=0 for f=1,60 do for i=1,200 do local it=its[i] local r=rects[it] local nx,ny=(r.x+i%5+1)%1000,(r.y+i%3)%700 local w,h=r.w,r.h rem(it) add(it,nx,ny,w,h) s=s+query(nx-10,ny-10,w+20,h+20) end end print(s)
