local function sum(...) local s=0 for i=1,select("#",...) do s=s+(select(i,...)) end return s end local t=0 for i=1,200000 do t=t+sum(i,1,2,3,4) end print(t)
