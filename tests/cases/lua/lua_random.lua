for i=1,5 do io.write(math.random(),' ') end print()
for _,sd in ipairs{0,1,42,1.5,-3,1e18,123456789} do math.randomseed(sd) print(sd,math.random(),math.random(10),math.random(5,8),math.random(-3,3),math.random(2.9),math.random(1.5,4),math.random("7"),math.random(1,2,3)) end
math.randomseed(7) local s,h=0,0 for i=1,3000 do local x=math.random(100) if x<50 then s=s+math.random(3,9) else h=(h*31+x)%1000003 end local y=math.random() if y<0.01 then h=h+math.random(#"abc") end end print(s,h)
local t={} for i=1,50 do t[i]=i end for r=1,40 do for i=#t,2,-1 do local j=math.random(i) t[i],t[j]=t[j],t[i] end end print(table.concat(t,' '))
local n=0 for i=1,400 do for j=1,20 do n=n+1 if math.random()<0.1 then break end end end print(n)
local o={x=0,y=0} for i=1,2000 do o.x=o.x+(math.random()-0.5) o.y=o.y+math.random(-1,1) if o.y>5 then o.y=0 math.randomseed(i) end end print(string.format('%.9f',o.x),o.y)
local k=0 while true do local a=math.random(1000) k=k+1 if a==7 then break end end print(k,math.random())
local z=0 for i=1,1000 do local f=i%2==0 and math.random or function() return 1 end z=z+f(5) end print(z)
print(pcall(math.random,{})) print(math.random(1e17)>0,math.random(0),math.random(5,3))
-- without arguments, in a function that runs often
do local rnd=math.random math.randomseed(5) local ps={} local function emit(n) for i=1,n do ps[#ps+1]={x=0,vx=rnd()*2-1,vy=-rnd()*3,life=1+rnd(),size=rnd(2,5)} end end local d=0
for f=1,1500 do emit(5) for i=#ps,1,-1 do local p=ps[i] p.life=p.life-1/60 if p.life<=0 then table.remove(ps,i) else p.x=p.x+p.vx d=d+p.size end end end print(#ps,d) end
