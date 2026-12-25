local function mk(k) local function a(x) return x+k end local function b(x) return a(x)*2 end return function(x) return b(a(x)) end end local n=0 for i=1,300000 do n=(n+mk(i)(2))%1000003 end print(n)
