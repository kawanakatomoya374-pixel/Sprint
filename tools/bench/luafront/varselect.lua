local function sum(...) local s=0 for i=1,select('#',...) do s=s+(select(i,...)) end return s end local t=0 for i=1,300000 do t=t+sum(i,2,3,4,i) end print(t)
