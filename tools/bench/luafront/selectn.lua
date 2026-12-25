local function f(...) local s=0 for i=1,select('#',...) do s=s+(select(i,...)) end return s end local s=0 for i=1,200000 do s=s+f(i,2,3,4,5) end print(s)
