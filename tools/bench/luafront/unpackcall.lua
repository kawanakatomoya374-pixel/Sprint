local unpack=unpack or table.unpack local function f(a,b,c,d) return a+b*c-d end local s=0 local t={1,2,3,4} for i=1,1000000 do t[1]=i%9 s=s+f(unpack(t)) end print(s)
