local function mk(a) return function(b) a=a+b return a end end local s=0 for i=1,2e6 do local f=mk(i) f(1) s=s+f(2)%9 end print(s)
