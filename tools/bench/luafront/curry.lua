local function add(a) return function(b) return function(c) return a+b+c end end end local s=0 for i=1,500000 do s=s+add(i)(2)(3) end print(s)
