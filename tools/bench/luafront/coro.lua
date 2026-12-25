local c=coroutine.wrap(function() local i=0 while true do i=i+1 coroutine.yield(i) end end) local s=0 for i=1,2e6 do s=s+c() end print(s)
