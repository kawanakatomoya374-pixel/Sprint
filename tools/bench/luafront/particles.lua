local ps={} math.randomseed(1) for i=1,2000 do ps[i]={x=i,y=0,vx=i%7,vy=i%5,life=100} end
for f=1,1000 do for i=#ps,1,-1 do local p=ps[i] p.x=p.x+p.vx*0.016 p.y=p.y+p.vy*0.016 p.vy=p.vy+9.8*0.016 if p.y>300 then p.y=0 p.vy=0 end end end local s=0 for _,p in ipairs(ps) do s=s+p.x+p.y end print(s)
