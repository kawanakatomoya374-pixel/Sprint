local A={} A.__index=A
local function newAnim(frames,d) local iv,t={0},0 for i=1,#frames do t=t+d[i%#d+1] iv[i+1]=t end return setmetatable({frames=frames,intervals=iv,total=t,timer=0,position=1,status="playing"},A) end
local function seek(iv,t) local h,l,i=#iv-1,1,1 while l<=h do i=math.floor((h+l)/2) if t>=iv[i+1] then l=i+1 elseif t<iv[i] then h=i-1 else return i end end return i end
function A:update(dt) if self.status~="playing" then return end self.timer=self.timer+dt local loops=math.floor(self.timer/self.total) if loops~=0 then self.timer=self.timer-self.total*loops end self.position=seek(self.intervals,self.timer) end
local as={} for i=1,50 do local f={} for j=1,3+i%9 do f[j]={x=j*16} end as[i]=newAnim(f,{0.1,0.05*(i%4+1)}) end
local s=0 for f=1,8000 do for i=1,#as do local a=as[i] a:update(0.016) s=s+a.frames[a.position].x end end print(s)
