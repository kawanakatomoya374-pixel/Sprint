local W,H=64,64 local sd=7 local g={} for y=1,H do g[y]={} for x=1,W do sd=(sd*16807)%2147483647 g[y][x]=sd%100<45 and '#' or '.' end end
local function count(g,x,y) local n=0 for dy=-1,1 do for dx=-1,1 do if not (dx==0 and dy==0) then local r=g[y+dy] local c=r and r[x+dx] if c==nil or c=='#' then n=n+1 end end end end return n end
for r=1,40 do local n={} for y=1,H do n[y]={} for x=1,W do local c=count(g,x,y) n[y][x]=(c>4 or (c==4 and g[y][x]=='#')) and '#' or '.' end end g=n end local s=0 for y=1,H do for x=1,W do if g[y][x]=='#' then s=s+1 end end end print(s)
