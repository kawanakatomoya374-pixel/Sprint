local i,o=love.thread.getChannel("in"),love.thread.getChannel("out")
local a,b,t=... o:push(a) o:push(b) o:push(t.k) o:push(love.graphics==nil)
while true do local v=i:demand() if v=="quit" then break elseif type(v)=="number" then o:push(v*v) elseif type(v)=="table" then v.s=v.s.."!" o:push(v) else o:push(v.."?") end end
