local L={} L.__index=L function L.new(n) local h,t={}, {} h.next=t t.prev=h return setmetatable({n=0,cap=n,map={},head=h,tail=t},L) end
function L:unlink(e) e.prev.next=e.next e.next.prev=e.prev end function L:front(e) local h=self.head e.next=h.next e.prev=h h.next.prev=e h.next=e end
function L:get(k) local e=self.map[k] if e then self:unlink(e) self:front(e) return e.v end end
function L:put(k,v) local e=self.map[k] if e then e.v=v self:unlink(e) self:front(e) return end if self.n>=self.cap then local o=self.tail.prev self:unlink(o) self.map[o.k]=nil self.n=self.n-1 end e={k=k,v=v} self.map[k]=e self:front(e) self.n=self.n+1 end
local c,x,hit=L.new(500),1,0 for i=1,400000 do x=(x*1103515245+12345)%2147483648 local k=math.floor(x/65536)%800 if c:get(k) then hit=hit+1 else c:put(k,i) end end print(hit)
