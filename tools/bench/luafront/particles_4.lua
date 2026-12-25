local P={} for i=1,2000 do P[i]={x=i%100,y=i%70,vx=(i%7)-3,vy=(i%5)-2,life=100+i%50} end
local function upd(dt) for i=#P,1,-1 do local p=P[i] p.x=p.x+p.vx*dt p.y=p.y+p.vy*dt p.vy=p.vy+9.8*dt p.life=p.life-1 if p.life<=0 then p.x=i%100 p.y=0 p.vy=-(i%5) p.life=100 end end end
for f=1,500 do upd(1/60) end local s=0 for i=1,#P do s=s+P[i].x+P[i].y end print(string.format("%.6f",s))
