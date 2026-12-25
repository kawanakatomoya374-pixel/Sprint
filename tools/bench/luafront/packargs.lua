local function f(...) local a={...} local s=0 for i=1,#a do s=s+a[i] end return s end local t=0 for i=1,400000 do t=t+f(i,2,3) end print(t)
