local x={t=0}
local function put(self,a,b,c) self.t=self.t+a+(b or 2)+(c or 3) end
x.put=put
for i=0,1999999 do x:put(i%4) x:put(1,nil,5) end
print(x.t)
