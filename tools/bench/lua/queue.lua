local cap=1024
local q = {}
for i=0,cap-1 do q[i]=0 end
local head, tail, cnt, s = 0,0,0,0
for i=0,2999999 do
  if cnt < cap and i % 3 ~= 2 then q[tail]=i tail=(tail+1)%cap cnt=cnt+1
  elseif cnt > 0 then s = s + q[head] head=(head+1)%cap cnt=cnt-1 end
end
print(s, cnt)
