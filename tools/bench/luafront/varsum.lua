local function sum(...) local s=0 for i=1,select("#",...) do s=s+(select(i,...)) end return s end local n=0 for i=1,300000 do n=n+sum(i,1,2,3) end print(n)
