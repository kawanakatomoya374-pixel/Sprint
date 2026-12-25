local t={n=0,name="x"} for i=1,40 do t[i]=i*i t.n=i end
print(#t,t.n,t[17],t.name) local s=0 for k,v in pairs(t) do if type(k)=='number' then s=s+k*v else s=s+(type(v)=='number' and v or 0) end end print(s)
for i,v in ipairs(t) do s=s+i*v end print(s) t[20]=nil print(#t,t[20],t[21]) t[20]=5 print(#t,t[20]) for i=40,10,-1 do t[i]=nil end print(#t) t[10.0]=7 print(t[10],#t,t[10.0])
table.insert(t,99) table.insert(t,3,55) print(#t,t[3],t[4],table.remove(t),table.remove(t,1),t[1],#t) table.sort(t) print(table.concat(t,","),unpack(t)) 
local u={} for i=1,30 do u[i]=i end u.n=30 u.x=1 print(#u,u.n,u[30],u[31]) u[31]=31 print(#u) local c=0 for k in pairs(u) do c=c+1 end print(c) local k,v=next(u) while k do u[k]=nil k,v=next(u,k) end print(next(u)) u[1]=3 u.n=1 print(#u,u.n,next(u))
u[-5]=1 u[1000]=2 print(u[-5],u[1000],u[1]) c=0 for k,v in pairs(u) do c=c+1 end print(c) print(pcall(next,u,"zz")) print(rawget(u,1),rawlen)

do   -- pushes compiled while the table is still small, then pairs over the names and the list; `pairs` traces of other tables must not take it over
    local O = {} O.__index = O
    function O:push(v) self.n = self.n + 1 self[self.n] = v end
    local a, b, o = {n = 3, 4, 5, 6}, {n = 0}, setmetatable({n = 0}, O)
    for i = 1, 400 do a[#a + 1] = i % 5 + 1 a.n = a.n + 1 end
    for i = 1, 80 do o:push(2) if b.n > 0 then b[b.n] = nil b.n = b.n - 1 end end
    for _, t in ipairs({a, b, {1, 2}, o, a, o}) do
        local q, e = 0, 0
        for k, v in pairs(t) do e = e + 1 q = q + (type(k) == "number" and k * v or #k * v) end
        print(t.n, q, e, t[1], t[2], #t)
    end
end
