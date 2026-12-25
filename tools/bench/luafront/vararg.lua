local function sum(...) local s=0 for i=1,select("#",...) do s=s+(select(i,...)) end return s end local n=0 for i=1,2e6 do n=n+sum(i,2,3,4) end print(n)
