local t=('the quick brown fox jumps over the lazy dog '):rep(40) local n=0 for i=1,1500 do local p=1 while true do local a,b=t:find('fox',p,true) if not a then break end n=n+a p=b+1 end end print(n)
