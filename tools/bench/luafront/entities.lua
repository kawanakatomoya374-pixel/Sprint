local E={} E.__index=E function E.new(i) return setmetatable({x=i%100,y=i%37,vx=(i%7)-3,vy=(i%5)-2,hp=100,alive=true,kind=i%3},E) end
function E:update(dt) self.x=self.x+self.vx*dt self.y=self.y+self.vy*dt if self.x<0 or self.x>100 then self.vx=-self.vx end if self.y<0 or self.y>100 then self.vy=-self.vy end if self.kind==1 then self.hp=self.hp-0.01 end end
local es={} for i=1,1000 do es[i]=E.new(i) end for f=1,600 do for _,e in ipairs(es) do if e.alive then e:update(0.016) end end end local s=0 for i,e in ipairs(es) do s=s+e.x+e.y+e.hp end print(string.format("%.6f",s))
