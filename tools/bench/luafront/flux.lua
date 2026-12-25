local ease={linear=function(p) return p end,quadout=function(p) p=1-p return 1-p*p end,quadinout=function(p) p=p*2 if p<1 then return .5*p*p else p=2-p return .5*(1-p*p)+.5 end end}
local tw={} local function to(obj,time,vars,e) local t={obj=obj,rate=1/time,progress=0,vars={},e=e or 'quadout'} for k,v in pairs(vars) do t.vars[k]={start=obj[k],diff=v-obj[k]} end tw[#tw+1]=t end
local obs={} for i=1,30 do obs[i]={x=0,y=i} to(obs[i],1+i%3,{x=100,y=50},({'linear','quadout','quadinout'})[i%3+1]) end
local done=0 for f=1,6000 do for i=#tw,1,-1 do local t=tw[i] t.progress=t.progress+t.rate*0.016 local p=t.progress local x=p>=1 and 1 or ease[t.e](p) for k,v in pairs(t.vars) do t.obj[k]=v.start+x*v.diff end if p>=1 then tw[i]=tw[#tw] tw[#tw]=nil done=done+1 to(t.obj,1+i%3,{x=100-t.obj.x,y=50+done%7},t.e) end end end
local s=0 for i=1,30 do s=s+obs[i].x+obs[i].y end print(done,string.format("%.5f",s))
